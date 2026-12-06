#pragma GCC optimize("Os")
#pragma GCC target("thumb")
#include "common.h"
#include <cstring>
#include <libtwl/ipc/ipcFifoSystem.h>
#include <libtwl/ipc/ipcSync.h>
#include "IpcChannels.h"
#include "LinkWifi.h"
#include "RfuMailbox.h"
#include "RfuDiag.h"
#include "RfuRadio.h"

unsigned int gRfuDiagAddr;

namespace {
constexpr u32 kWireMagic = 0x31524647;
constexpr u32 kRsAdvMagic = 0x52534C4Bu; // "RSLK"
constexpr u32 kRsGoMagic  = 0x5253474Fu; // "RSGO"
constexpr unsigned kTxBudget = 1;
constexpr unsigned kLocalChannel = 11;
constexpr u32 kRepeatDelayPolls = 8; // ~16 ms at 500 Hz (2 ms) timer polling
constexpr u32 kFastPollHoldVBlanks = 300; // ~5 s hold after last RFU TX/RX
constexpr unsigned kRelWin = 4;
constexpr u32 kRelRetxPolls = 35;      // ~70 ms normal retransmit
constexpr u32 kRelFastRetxPolls = 10;  // ~20 ms fast retransmit on SACK gap
constexpr u32 kRelSlowAfterPolls = 750; // ~1.5 s before backing off retx cadence
constexpr u32 kRelSlowRetxPolls = 100; // ~200 ms backed-off retransmit (never silently drops)

struct Wire {
    u32 magic, sequence;
    Message msg;
};
static_assert(sizeof(Wire) == 120);

struct RelTrailer {
    u16 session; // low 16 bits of (sender ^ recipient), non-zero
    u16 relSeq;  // 1..65535 for reliable data; 0 for standalone ACK
    u16 relAck;  // highest contiguous relSeq delivered (0 = none yet)
    u16 relMask; // bit i (0..3) => relInc(relAck, i+2) buffered out-of-order
};
static_assert(sizeof(RelTrailer) == 8);
static_assert(sizeof(Wire) + sizeof(RelTrailer) == 128);

struct RelTxSlot {
    bool active;
    bool fastRetx;
    u16 relSeq;
    u32 firstSendPoll;
    u32 lastSendPoll;
    u16 dstMac[3];
    Message msg;
};

struct RelRxSlot {
    bool valid;
    u16 relSeq;
    Message msg;
};

struct Remote {
    u32 id;
    u32 sequence;
    u32 seqMask;
    u32 lastSeen;
    u16 mac[3];
};

Mailbox* volatile requested;
Mailbox* box;
bool attempted;
bool activeOnline;
bool isCableSession;
u32 switchWait;
u32 txSequence;
u32 vblankTick;
u32 pollTick;
u32 fastPollUntil;
Remote remotes[4];
unsigned nextRemote;
Wire repeatPacket;
u16 repeatMac[3];
u32 repeatBytes;
u32 repeatAt;
u8 repeatLeft;

// Session-bound online reliable Payload stream for Wireless RFU (4-slot TX + 4-slot RX)
u16 relSession;
u16 relTxNext;
u16 relRxNext;
bool relRxAny;
u32 relMyId;
u32 relPeerId;
u16 relLastPeerMac[3];
bool relAckDirty;
u32 relAckAt;
u8 relPktBuf[128];
RelTxSlot relTx[kRelWin];
RelRxSlot relRx[kRelWin];
u32 diagLastRxWseq;
u16 diagLastRxSeq;
u32 diagLastEchoVBlank;
u32 diagLastDownReason;

constexpr u16 broadcast[3] = {0xffff, 0xffff, 0xffff};

static inline u16 relInc(u16 s)
{
    return (s == 0xFFFFu) ? 1u : static_cast<u16>(s + 1u);
}

static inline u16 relDec(u16 s)
{
    return (s <= 1u) ? 0xFFFFu : static_cast<u16>(s - 1u);
}

static inline s32 relDiff(u16 a, u16 b)
{
    s32 d = static_cast<s32>(a) - static_cast<s32>(b);
    if (d > 32767) d -= 65535;
    else if (d < -32767) d += 65535;
    return d;
}

static inline u16 makeRelSession(u32 a, u32 b)
{
    u16 s = static_cast<u16>((a ^ b) & 0xFFFFu);
    return s ? s : 1u;
}

static RelRxSlot* findRelRx(u16 seq)
{
    for (unsigned i = 0; i < kRelWin; ++i)
        if (relRx[i].valid && relRx[i].relSeq == seq)
            return &relRx[i];
    return nullptr;
}

static void relReset(u16 newSession)
{
    relSession = newSession;
    relTxNext = 1u;
    relRxNext = 1u;
    relRxAny = false;
    relMyId = 0;
    relPeerId = 0;
    relAckDirty = false;
    relAckAt = 0;
    for (unsigned i = 0; i < kRelWin; ++i)
    {
        relTx[i].active = false;
        relTx[i].fastRetx = false;
        relRx[i].valid = false;
    }
}

static void relBind(u32 myId, u32 peerId)
{
    relReset(makeRelSession(myId, peerId));
    relMyId = myId;
    relPeerId = peerId;
}

static void observeMode(const Message& msg)
{
    if (msg.type == Advertisement)
    {
        if (msg.length == 2 && msg.words[0] == kRsAdvMagic)
        {
            if (!isCableSession)
            {
                isCableSession = true;
                relReset(0);
            }
        }
        else if (msg.length == 6)
        {
            isCableSession = false;
        }
    }
    else if (msg.type == Payload && msg.length == 1 && msg.words[0] == kRsGoMagic)
    {
        if (!isCableSession)
        {
            isCableSession = true;
            relReset(0);
        }
    }
}

static u16 buildRelAck(u16* outMask)
{
    const u16 ack = relRxAny ? relDec(relRxNext) : 0u;
    u16 mask = 0u;
    u16 probe = relRxNext;
    for (unsigned i = 0; i < kRelWin; ++i)
    {
        probe = relInc(probe);
        if (findRelRx(probe))
            mask |= static_cast<u16>(1u << i);
    }
    *outMask = mask;
    return ack;
}

static bool pushToArm9(const Message& msg)
{
    const u32 head = box->inHead.value;
    if (head - box->inTail.value >= kQueueSize)
        return false;
    box->in[head % kQueueSize] = msg;
    asm volatile("" ::: "memory");
    box->inHead.value = head + 1;
    if (msg.type != Advertisement)
        fastPollUntil = vblankTick + kFastPollHoldVBlanks;
    if (msg.type == Payload || msg.type == Joined || msg.type == Leave)
        ipc_triggerArm7Irq();
    return true;
}

static bool drainRelRx()
{
    bool pushed = false;
    for (unsigned step = 0; step < kRelWin; ++step)
    {
        auto* s = findRelRx(relRxNext);
        if (!s)
            break;
        if (!pushToArm9(s->msg))
            break;
        s->valid = false;
        relRxAny = true;
        relRxNext = relInc(relRxNext);
        pushed = true;
    }
    if (pushed)
    {
        relAckDirty = true;
        relAckAt = pollTick + 3u;
    }
    return pushed;
}

static bool sendRelWire(const u16* dst, const Message& msg, u16 relSeq)
{
    Wire* w = reinterpret_cast<Wire*>(relPktBuf);
    w->magic = kWireMagic;
    w->sequence = txSequence + 1;
    w->msg = msg;
    const u32 baseBytes = offsetof(Wire, msg.words) + msg.length * 4;
    RelTrailer tr{};
    tr.session = relSession;
    tr.relSeq = relSeq;
    tr.relAck = buildRelAck(&tr.relMask);
    memcpy(relPktBuf + baseBytes, &tr, sizeof(tr));
    const u32 totalBytes = baseBytes + sizeof(tr);
    if (!lwifi_sendFrame(dst, relPktBuf, totalBytes, w->sequence, msg.type))
        return false;
    txSequence = w->sequence;
    relAckDirty = false;
    if (rfuDiagBlock()->a7.magic == RFU_DIAG_MAGIC)
        rfuDiagEvent(RFUD_TX_ACCEPT, msg.type, w->sequence,
            (msg.recipient & 0xFF) | ((msg.length & 0x3F) << 8), rfuDiagBlock()->a7.arm7Tick);
    return true;
}

static void processRelAck(const RelTrailer& tr)
{
    if (!tr.relAck && !tr.relMask)
        return;
    u16 highestAcked = tr.relAck;
    for (unsigned i = 0; i < kRelWin; ++i)
    {
        auto& s = relTx[i];
        if (!s.active)
            continue;
        if (tr.relAck != 0)
        {
            const s32 d = relDiff(s.relSeq, tr.relAck);
            if (d <= 0)
            {
                s.active = false;
                continue;
            }
            if (d >= 2 && d <= static_cast<s32>(kRelWin) + 1 && (tr.relMask & (1u << (d - 2))))
            {
                s.active = false;
                if (highestAcked == 0 || relDiff(s.relSeq, highestAcked) > 0)
                    highestAcked = s.relSeq;
                continue;
            }
        }
        else
        {
            if (s.relSeq >= 2u && s.relSeq < 2u + kRelWin &&
                (tr.relMask & (1u << (s.relSeq - 2u))))
            {
                s.active = false;
                if (highestAcked == 0 || relDiff(s.relSeq, highestAcked) > 0)
                    highestAcked = s.relSeq;
            }
        }
    }
    if (highestAcked != 0)
    {
        for (unsigned i = 0; i < kRelWin; ++i)
        {
            auto& s = relTx[i];
            if (s.active && relDiff(s.relSeq, highestAcked) < 0)
                s.fastRetx = true;
        }
    }
}

u32 endpoint(const u16* mac)
{
    u32 hash = 2166136261u;
    for (unsigned i = 0; i < 3; ++i)
        hash = (hash ^ mac[i]) * 16777619u;
    return (((hash ^ (hash >> 16)) % 4095) + 1) << 4;
}

Remote* findRemote(u32 id)
{
    for (auto& remote : remotes)
        if (remote.id == id)
            return &remote;
    return nullptr;
}

void received(const u16* mac, const u8* data, u32 bytes)
{
    RfuDiag* diag = rfuDiagBlock();
    const bool diagOn = diag->a7.magic == RFU_DIAG_MAGIC;
    if (diagOn)
        diag->a7.cntRxRfu++;

    u32 reject = RFUD_RJ_NONE;
    u32 seq = 0, type = 0;
    bool hasRel = false;
    RelTrailer trailer{};
    if (bytes < offsetof(Wire, msg.words) || bytes > sizeof(Wire) + sizeof(RelTrailer))
        reject = RFUD_RJ_WIRE_SIZE;
    Wire packet{};
    if (!reject)
    {
        const u32 copyLen = bytes <= sizeof(Wire) ? bytes : sizeof(Wire);
        memcpy(&packet, data, copyLen);
        seq = packet.sequence;
        type = packet.msg.type;
        const auto& msg = packet.msg;
        const u32 baseBytes = offsetof(Wire, msg.words) + msg.length * 4;
        if (packet.magic != kWireMagic)
            reject = RFUD_RJ_WIRE_MAGIC;
        else if (!packet.sequence || msg.type < Advertisement || msg.type > Leave)
            reject = RFUD_RJ_WIRE_TYPE;
        else if (msg.length > kWords)
            reject = RFUD_RJ_WIRE_LEN;
        else if (box->online.enabled && msg.type == Payload && bytes == baseBytes + sizeof(RelTrailer))
        {
            hasRel = true;
            memcpy(&trailer, data + baseBytes, sizeof(RelTrailer));
        }
        else if (bytes != baseBytes)
            reject = RFUD_RJ_WIRE_LEN;
        else if (!box->online.enabled && (msg.sender & ~15u) != endpoint(mac))
            reject = RFUD_RJ_SENDER;
        else if ((msg.sender & ~15u) == box->endpoint)
            reject = RFUD_RJ_SELF;
        else if (msg.recipient && (msg.recipient & ~15u) != box->endpoint)
            reject = RFUD_RJ_RECIPIENT;

        if (!reject && hasRel)
        {
            if ((msg.sender & ~15u) == box->endpoint)
                reject = RFUD_RJ_SELF;
            else if (msg.recipient && (msg.recipient & ~15u) != box->endpoint)
                reject = RFUD_RJ_RECIPIENT;
        }
    }
    if (reject)
    {
        if (diagOn)
        {
            diag->a7.cntRxReject++;
            rfuDiagEvent(RFUD_RX_REJECT, type, seq, reject | (bytes << 8), diag->a7.arm7Tick);
        }
        return;
    }

    const auto& msg = packet.msg;
    auto* remote = findRemote(msg.sender);
    const bool remoteFresh = remote && vblankTick - remote->lastSeen < 180;
    if (remoteFresh)
    {
        if (!box->online.enabled && memcmp(remote->mac, mac, sizeof(remote->mac)) != 0)
        {
            if (diagOn)
                diag->a7.cntRxReject++;
            return;
        }
        const s32 delta = static_cast<s32>(packet.sequence - remote->sequence);
        if (!box->online.enabled)
        {
            if (delta <= 0)
            {
                if (diagOn)
                    diag->a7.cntRxReject++;
                return;
            }
        }
        else if (delta <= -32 || (delta <= 0 && (remote->seqMask & (1u << (-delta)))))
        {
            if (diagOn)
                diag->a7.cntRxReject++;
            return;
        }
    }

    // Non-reliable / Local path: check mailbox capacity BEFORE recording Wire sequence
    if (!hasRel && box->inHead.value - box->inTail.value >= kQueueSize)
    {
        if (diagOn)
        {
            diag->a7.cntRxReject++;
            rfuDiagEvent(RFUD_RX_REJECT, type, seq, RFUD_RJ_QUEUE_FULL | (bytes << 8), diag->a7.arm7Tick);
        }
        return;
    }

    // Reliable in-order packet when mailbox is full: do not pollute Wire dedup state
    if (hasRel && trailer.relSeq != 0)
    {
        const u16 expectedSess = makeRelSession(msg.sender, msg.recipient);
        if (trailer.session == expectedSess && relSession == expectedSess &&
            msg.sender == relPeerId && msg.recipient == relMyId &&
            relDiff(trailer.relSeq, relRxNext) == 0 &&
            box->inHead.value - box->inTail.value >= kQueueSize)
        {
            if (diagOn)
            {
                diag->a7.cntRxReject++;
                rfuDiagEvent(RFUD_RX_REJECT, type, seq, RFUD_RJ_QUEUE_FULL | (bytes << 8), diag->a7.arm7Tick);
            }
            return;
        }
    }

    bool isFreshSeq = true;
    if (!remote)
    {
        remote = &remotes[nextRemote++ % 4];
        remote->id = msg.sender;
        remote->sequence = packet.sequence;
        remote->seqMask = 1u;
    }
    else if (!remoteFresh)
    {
        remote->sequence = packet.sequence;
        remote->seqMask = 1u;
    }
    else
    {
        const s32 delta = static_cast<s32>(packet.sequence - remote->sequence);
        isFreshSeq = (delta > 0);
        if (delta > 0)
        {
            remote->seqMask = (delta >= 32) ? 1u : ((remote->seqMask << delta) | 1u);
            remote->sequence = packet.sequence;
        }
        else if (delta > -32)
        {
            remote->seqMask |= (1u << (-delta));
        }
    }
    remote->lastSeen = vblankTick;
    memcpy(remote->mac, mac, sizeof(remote->mac));
    diagLastRxWseq = packet.sequence;
    if (hasRel)
        diagLastRxSeq = trailer.relSeq;
    else if (msg.type == Payload && msg.length == 5)
        diagLastRxSeq = static_cast<u16>(msg.words[0] & 0xFFFFu);

    observeMode(msg);

    if (msg.type == Leave && relSession != 0 &&
        msg.sender == relPeerId && msg.recipient == relMyId)
    {
        relReset(0);
    }

    if (hasRel)
    {
        const u16 expectedSess = makeRelSession(msg.sender, msg.recipient);
        if (isCableSession || relSession == 0 || trailer.session != expectedSess ||
            trailer.session != relSession || msg.sender != relPeerId || msg.recipient != relMyId)
            return;
        memcpy(relLastPeerMac, mac, sizeof(relLastPeerMac));
        processRelAck(trailer);
        if (trailer.relSeq == 0)
        {
            if (diagOn)
                diag->a7.cntRxAccept++;
            return;
        }
        const s32 d = relDiff(trailer.relSeq, relRxNext);
        if (d < 0)
        {
            relAckDirty = true;
            relAckAt = pollTick + 2u;
            return;
        }
        if (d == 0)
        {
            if (!pushToArm9(msg))
            {
                if (diagOn)
                {
                    diag->a7.cntRxReject++;
                    rfuDiagEvent(RFUD_RX_REJECT, type, seq, RFUD_RJ_QUEUE_FULL | (bytes << 8), diag->a7.arm7Tick);
                }
                return;
            }
            relRxAny = true;
            relRxNext = relInc(relRxNext);
            drainRelRx();
            relAckDirty = true;
            relAckAt = pollTick + 3u;
        }
        else if (d < static_cast<s32>(kRelWin))
        {
            if (!findRelRx(trailer.relSeq))
            {
                for (unsigned i = 0; i < kRelWin; ++i)
                {
                    if (!relRx[i].valid)
                    {
                        relRx[i].valid = true;
                        relRx[i].relSeq = trailer.relSeq;
                        relRx[i].msg = msg;
                        break;
                    }
                }
            }
            relAckDirty = true;
            relAckAt = pollTick;
        }
        else
        {
            relAckDirty = true;
            relAckAt = pollTick;
        }
        if (diagOn)
        {
            diag->a7.cntRxAccept++;
            rfuDiagEvent(RFUD_RX_ACCEPT, type, seq,
                (msg.sender & 0xFF) | ((msg.recipient & 0xFF) << 8), diag->a7.arm7Tick);
        }
        return;
    }

    if (repeatLeft &&
        (!repeatPacket.msg.recipient || msg.sender == repeatPacket.msg.recipient) &&
        ((repeatPacket.msg.type == Join && msg.type == Joined) ||
         (repeatPacket.msg.type == Payload && msg.type == Payload && isFreshSeq)))
        repeatLeft = 0;

    if (!pushToArm9(msg))
    {
        if (diagOn)
        {
            diag->a7.cntRxReject++;
            rfuDiagEvent(RFUD_RX_REJECT, type, seq, RFUD_RJ_QUEUE_FULL | (bytes << 8), diag->a7.arm7Tick);
        }
        return;
    }
    if (diagOn)
    {
        diag->a7.cntRxAccept++;
        rfuDiagEvent(RFUD_RX_ACCEPT, type, seq,
            (msg.sender & 0xFF) | ((msg.recipient & 0xFF) << 8), diag->a7.arm7Tick);
    }
}

void requestedMailbox(u32, u32 data, void*)
{
    const u32 address = data << 5;
    if (address >= 0x02040000 && address <= 0x02200000 - sizeof(Mailbox) && !requested)
        requested = reinterpret_cast<Mailbox*>(address);
}
}

void diagAddress(u32, u32 data, void*)
{
    const u32 address = data << 5;
    if (address >= 0x02000000 && address < 0x02200000)
        gRfuDiagAddr = address;
}

void rfu_radioRegister()
{
    ipc_setChannelHandler(IPC_CHANNEL_RFU, requestedMailbox, nullptr);
    ipc_setChannelHandler(RFU_DIAG_IPC_CHANNEL, diagAddress, nullptr);
}

bool rfu_radioIsActive()
{
    return box != nullptr;
}

bool rfu_radioWantsFastPoll()
{
    if (!box)
        return false;
    if (box->online.enabled && !lwifi_onlineIsReady())
        return true;
    return fastPollUntil != 0 && static_cast<s32>(fastPollUntil - vblankTick) > 0;
}

static enum LwifiInitCode initTransport(Mailbox* m, bool online, u32* rfPinsStatus, u32* powerClock)
{
    if (online && m->online.ssidLen > 0 && m->online.serverIp != 0)
    {
        LwifiOnlineCfg cfg{};
        cfg.serverIp = m->online.serverIp;
        cfg.roomId = m->online.roomId;
        cfg.serverPort = m->online.serverPort ? m->online.serverPort : 37373;
        cfg.ssidLen = m->online.ssidLen > 32 ? 32 : m->online.ssidLen;
        memcpy(cfg.ssid, m->online.ssid, cfg.ssidLen);
        cfg.stageOut = &m->online.stage;
        cfg.myIpOut = &m->online.myIp;
        cfg.peersOut = &m->online.peers;
        cfg.rxCountOut = &m->online.rxCount;
        return lwifi_initOnline(&cfg, rfPinsStatus, powerClock);
    }
    m->online.stage = ONL_OFF;
    m->online.myIp = 0;
    m->online.peers = 0;
    return lwifi_init(kLocalChannel, rfPinsStatus, powerClock);
}

void rfu_radioUpdate(bool isVBlank)
{
    if (!box)
    {
        auto* candidate = requested;
        if (attempted || !candidate || candidate->magic != kMailboxMagic)
            return;
        attempted = true;
        candidate->radioStage = 1;
        if (isDSiMode() && !lwifi_selectNtrMode())
        {
            candidate->radioStage = 4;
            return;
        }
        u32 rfPinsStatus, powerClock;
        const bool wantOnline = candidate->online.enabled && candidate->online.ssidLen > 0 && candidate->online.serverIp != 0;
        enum LwifiInitCode initCode = initTransport(candidate, wantOnline, &rfPinsStatus, &powerClock);
        candidate->initCode = initCode;
        candidate->rfPinsStatus = rfPinsStatus;
        candidate->powerClock = powerClock;
        if (initCode != LWIFI_OK)
        {
            lwifi_restoreMode();
            candidate->radioStage = 3;
            return;
        }
        activeOnline = wantOnline;
        isCableSession = false;
        box = candidate;
        relReset(0);
        lwifi_setRxCallback(received);
        box->endpoint = endpoint(gLinkWifiMac);
        box->extKeys = *reinterpret_cast<volatile u16*>(0x04000136);
        box->radioStage = 2;
    }
    const bool wantOnline = box->online.enabled && box->online.ssidLen > 0 && box->online.serverIp != 0;
    if (wantOnline != activeOnline)
    {
        const bool canFlushOut = (box->outTail.value != box->outHead.value) &&
                                 (!activeOnline || lwifi_onlineIsReady()) &&
                                 switchWait < 5u;
        if (canFlushOut)
        {
            if (isVBlank) ++switchWait;
        }
        else
        {
            switchWait = 0;
            box->radioStage = 1;
            repeatLeft = 0;
            isCableSession = false;
                relReset(0);
            memset(remotes, 0, sizeof(remotes));
            nextRemote = 0;
            box->outTail.value = box->outHead.value;
            u32 rfPinsStatus, powerClock;
            if (initTransport(box, wantOnline, &rfPinsStatus, &powerClock) == LWIFI_OK)
            {
                activeOnline = wantOnline;
                lwifi_setRxCallback(received);
            }
            else
            {
                activeOnline = false;
                initTransport(box, false, &rfPinsStatus, &powerClock);
                lwifi_setRxCallback(received);
            }
            box->radioStage = 2;
            return;
        }
    }
    else
    {
        switchWait = 0;
    }
    if (isVBlank)
    {
        box->extKeys = *reinterpret_cast<volatile u16*>(0x04000136);
        ++vblankTick;
        lwifi_onlineVBlank();
        RfuDiag* diag = rfuDiagBlock();
        if (diag->a7.magic == RFU_DIAG_MAGIC)
            diag->a7.arm7Tick++;
    }
    ++pollTick;
    lwifi_poll();

    if (activeOnline && !isCableSession && relSession != 0)
        drainRelRx();

    if (box->outTail.value != box->outHead.value)
        fastPollUntil = vblankTick + kFastPollHoldVBlanks;

    bool sent = false;

    // Step 1: Online Wireless RFU reliable retransmit (bypassed for Virtual Cable)
    if (activeOnline && !isCableSession && relSession != 0)
    {
        int pick = -1;
        for (unsigned i = 0; i < kRelWin; ++i)
        {
            auto& s = relTx[i];
            if (!s.active)
                continue;
            const u32 waitPolls = s.fastRetx ? kRelFastRetxPolls
                : ((pollTick - s.firstSendPoll >= kRelSlowAfterPolls) ? kRelSlowRetxPolls : kRelRetxPolls);
            if (pollTick - s.lastSendPoll >= waitPolls)
            {
                if (pick < 0 || relDiff(s.relSeq, relTx[pick].relSeq) < 0)
                    pick = static_cast<int>(i);
            }
        }
        if (pick >= 0)
        {
            auto& s = relTx[pick];
            if (sendRelWire(s.dstMac, s.msg, s.relSeq))
            {
                s.lastSendPoll = pollTick;
                s.fastRetx = false;
                sent = true;
            }
        }
    }

    // Step 2: Drain new messages from ARM9 out-queue
    if (!sent)
    {
        for (unsigned i = 0; i < kTxBudget && box->outTail.value != box->outHead.value; ++i)
        {
            const u32 tail = box->outTail.value;
            const auto& msg = box->out[tail % kQueueSize];
            if (msg.length > kWords)
            {
                box->outTail.value = tail + 1;
                continue;
            }
            observeMode(msg);
            const auto* remote = msg.recipient ? findRemote(msg.recipient) : nullptr;
            const u16* dst = remote ? remote->mac : broadcast;

            // Only Wireless RFU uses the 4-slot reliable Payload stream;
            // Virtual Cable has its own roundSeq + win=3u + 6u retransmit in Rfu.cpp.
            if (activeOnline && !isCableSession && msg.type == Payload && msg.length > 0 && msg.recipient)
            {
                if (relSession == 0 || relMyId != msg.sender || relPeerId != msg.recipient)
                    relBind(msg.sender, msg.recipient);
                int freeIdx = -1;
                for (unsigned k = 0; k < kRelWin; ++k)
                {
                    if (!relTx[k].active) { freeIdx = static_cast<int>(k); break; }
                }
                if (freeIdx < 0)
                    break;
                const u16 rseq = relTxNext;
                if (!sendRelWire(dst, msg, rseq))
                    break;
                auto& slot = relTx[freeIdx];
                slot.active = true;
                slot.fastRetx = false;
                slot.relSeq = rseq;
                slot.firstSendPoll = pollTick;
                slot.lastSendPoll = pollTick;
                memcpy(slot.dstMac, dst, sizeof(slot.dstMac));
                slot.msg = msg;
                relTxNext = relInc(relTxNext);
                memcpy(relLastPeerMac, dst, sizeof(relLastPeerMac));
                box->outTail.value = tail + 1;
                sent = true;
                break;
            }

            if (msg.type == Leave)
            {
                if (relSession != 0 && (!msg.recipient || (msg.sender == relMyId && msg.recipient == relPeerId)))
                    relReset(0);
            }
            else if (activeOnline && !isCableSession && (msg.type == Join || msg.type == Joined) && msg.sender && msg.recipient)
            {
                if (relSession == 0 || relMyId != msg.sender || relPeerId != msg.recipient)
                    relBind(msg.sender, msg.recipient);
            }

            const Wire packet{kWireMagic, txSequence + 1, msg};
            const u32 wireBytes = offsetof(Wire, msg.words) + msg.length * 4;
            if (!lwifi_sendFrame(dst, &packet, wireBytes, packet.sequence, msg.type))
                break;
            txSequence = packet.sequence;
            box->outTail.value = tail + 1;
            sent = true;
            if ((!activeOnline && msg.type == Payload) || msg.type == Joined || msg.type == Leave)
            {
                repeatPacket = packet;
                memcpy(repeatMac, dst, sizeof(repeatMac));
                repeatBytes = wireBytes;
                repeatAt = pollTick + (activeOnline ? 35u : kRepeatDelayPolls);
                repeatLeft = activeOnline ? 2u : 1u;
            }
            else
            {
                repeatLeft = 0;
            }
            if (rfuDiagBlock()->a7.magic == RFU_DIAG_MAGIC)
                rfuDiagEvent(RFUD_TX_ACCEPT, msg.type, packet.sequence,
                    (msg.recipient & 0xFF) | ((msg.length & 0x3F) << 8), rfuDiagBlock()->a7.arm7Tick);
        }
    }

    // Step 3: Standalone ACK for Wireless RFU when no reverse Payload piggybacks it
    if (!sent && activeOnline && !isCableSession && relAckDirty &&
        relSession != 0 && relPeerId != 0 && static_cast<s32>(pollTick - relAckAt) >= 0)
    {
        Message ackMsg{};
        ackMsg.type = Payload;
        ackMsg.sender = relMyId;
        ackMsg.recipient = relPeerId;
        ackMsg.length = 0;
        if (sendRelWire(relLastPeerMac, ackMsg, 0u))
            sent = true;
    }

    // Step 4: Legacy / control-frame repeat
    if (!sent && repeatLeft && static_cast<s32>(pollTick - repeatAt) >= 0)
    {
        if (lwifi_sendFrame(repeatMac, &repeatPacket, repeatBytes,
            repeatPacket.sequence, repeatPacket.msg.type))
        {
            --repeatLeft;
            repeatAt = pollTick + (activeOnline ? 35u : kRepeatDelayPolls);
            sent = true;
        }
    }

    // Step 5: Read-only 32-byte RGD7 diagnostic summary via G3_ECHO_REQ (idle slot only)
    if (!sent && activeOnline && lwifi_onlineIsReady())
    {
        RfuDiag* diag = rfuDiagBlock();
        const u32 downR = (diag->a7.magic == RFU_DIAG_MAGIC) ? diag->a9.downReason : 0u;
        const bool downEdge = (downR != 0u && downR != diagLastDownReason);
        const bool periodic = (relSession != 0u || isCableSession) && (vblankTick - diagLastEchoVBlank >= 120u);
        if (downEdge || periodic)
        {
            u32 relMask = 0u;
            for (unsigned i = 0; i < kRelWin; ++i)
                if (relTx[i].active) relMask |= (1u << i);
            const u32 mode = isCableSession ? 2u : 1u;
            const u32 peerBits = (relSession ? 1u : 0u) | ((diag->a9.reserved9 & 1u) << 1);
            const u32 outQ = (box->outHead.value - box->outTail.value) & 0xFFu;
            const u32 inQ  = (box->inHead.value - box->inTail.value) & 0xFFu;
            u32 pkt[8];
            pkt[0] = 0x37444752u; // "RGD7"
            pkt[1] = (downR & 0xFu) | (mode << 4) | (peerBits << 8) | (relMask << 12) | (outQ << 16) | (inQ << 24);
            pkt[2] = diag->a9.downDelta;
            pkt[3] = diag->a9.downTick;
            pkt[4] = diagLastRxWseq;
            pkt[5] = static_cast<u32>(diagLastRxSeq) | ((diag->a9.lastRx26W0 & 0xFFFFu) << 16);
            pkt[6] = (diag->a7.cntRxAccept & 0xFFFFu) | ((diag->a7.cntRxReject & 0xFFFFu) << 16);
            pkt[7] = (diag->a9.cntTxEnq & 0xFFFFu) | ((diag->a7.cntTxDone & 0xFFFFu) << 16);
            if (lwifi_sendOnlineEcho(pkt, sizeof(pkt)))
            {
                diagLastEchoVBlank = vblankTick;
                if (downEdge)
                    diagLastDownReason = downR;
            }
        }
    }
}
