// BPRJ00 RFU command adapter. The desktop transport copies whole messages
// between instances. It never accesses the game's STWI buffers or registers.
#pragma GCC optimize("Os,no-jump-tables")
#include "common.h"
#include "cp15.h"
#include "GbaHeader.h"
#include "MemoryEmulator/RomDefs.h"
#include "SdCache/SdCache.h"
#include "VirtualMachine/VMDtcm.h"
#include "Rfu.h"
#include "RfuMailbox.h"
#include "RfuDiag.h"

extern "C" unsigned char __rfu_diag_start[];
[[gnu::section(".ewram.bss")]] unsigned int gRfuDiagAddr;
#include "IpcChannels.h"
#include <libtwl/ipc/ipcFifo.h>
#include <libtwl/ipc/ipcFifoSystem.h>

namespace {
static inline void ldiagWindow(unsigned, u32) {}
constexpr unsigned kPeerLife = 180;
constexpr unsigned kChildWait = 32;
constexpr unsigned kParentWait = 8;
constexpr unsigned kLeaveGrace = 60;
constexpr u32 kSerialIrqInstruction = 0xef980000;

struct Stwi {
    u32 state;
    u8 reqLength, reqNext, reqCommand, ackLength, ackNext, ackCommand;
    u16 timerSelect;
    u32 timerState;
    u8 timerActive, unused11;
    u16 error;
    u8 master, recovery, unused16, unused17;
    u32 reqCallback, mscCallback, idCallback;
    u32* tx;
    u32* rx;
    u8 busy;
};
static_assert(offsetof(Stwi, master) == 0x14 && offsetof(Stwi, busy) == 0x2c);

struct Endpoint {
    unsigned tick, generation, advertisementAt, waitAt, joinAt, peerLeftAt, lastTx24Tick;
    u32 id, peer, candidate, joining, lastPeer;
    bool hosting, scanning, parent, waiting, lost, emptyReply, peerLeft, disconnected, gotPayload, hasPendingTx24;
    u8 event, eventLength;
    u32 eventData;
    unsigned payloadRead, payloadWrite;
    u32 advertisement[6], candidateAdvertisement[6];
    Message payloads[kQueueSize], lastTx;
};

[[gnu::section(".ewram.bss")]] Endpoint state;
[[gnu::section(".ewram.bss")]] bool enabled;
[[gnu::section(".ewram.bss")]] u32 activeStwiPtr;

struct RsState {
    u32 tick, lastPeer, joinAt, lastTxTick, peerLeftAt;
    u32 peer, joining, roundSeq, sendSeq;
    u8 linkState, txHead, txTail;
    bool parent, peerLeft;
    u32 myRing[32][5];
    u32 peerRing[32][4];
    u32 peerSeq[32];
    u32 retxTick[32];
    u32 txQueue[64][4];
};
[[gnu::section(".ewram.bss")]] RsState rs;
[[gnu::section(".ewram.bss")]] bool rsOnly;
[[gnu::section(".ewram.bss")]] bool hasCable;
[[gnu::section(".ewram.bss")]] bool rsRecvTransposed;
[[gnu::section(".ewram.bss")]] u32 rsGLinkAddr;
[[gnu::section(".ewram.bss")]] u32 emWirelessTypeAddr;
[[gnu::section(".ewram.bss")]] u32 emRfuGetMpIdAddr;
[[gnu::section(".ewram.bss")]] u8 linkMode; // 0=OFF, 1=RFU, 2=CABLE
[[gnu::section(".ewram.bss")]] u8 prevCombo;
[[gnu::section(".ewram.bss")]] u8 flashTicks;
[[gnu::section(".ewram.bss")]] u8 modeFlash;
constexpr u32 kRsAdvMagic = 0x52534C4Bu; // "RSLK"
constexpr u32 kRsGoMagic  = 0x5253474Fu; // "RSGO"
constexpr u32 kRsGLinkSize = 0xFC0u;
extern "C" [[gnu::used]] const char gGbr3RfuBuildTag[] = "GBR3_RFU_v1.4_onl";

extern "C" {
[[gnu::section(".ewram.bss")]] Mailbox gRfuMailbox;
[[gnu::section(".ewram.bss"), gnu::aligned(8)]] u32 gRfuSvcStack[128];
// Diagnostics only: lets the desktop harness read back why an install did or
// did not happen (see run_patchsave.py peek lines).
[[gnu::section(".ewram.bss")]] u32 gRfuDiagResult;
[[gnu::section(".ewram.bss")]] u32 gRfuDiagGameCode;
[[gnu::section(".ewram.bss")]] u32 gRfuDiagRevision;
[[gnu::section(".ewram.bss")]] u32 gRfuDiagSignature;
[[gnu::section(".ewram.bss")]] u32 gRfuDiagCalled;
}

// EWRAM: vrama is exactly full (ColorLut alone takes 64KB), and this
// code is only entered on install and on GBA SWI/vblank, so the EWRAM
// instruction cache covers it (same placement as ExternalPatch).
[[gnu::section(".ewram")]] static bool gameRam(u32 address, unsigned length)
{
    return (address & 3) == 0 &&
        ((address >= 0x02000000 && address <= 0x02040000 - length) ||
         (address >= 0x03000000 && address <= 0x03008000 - length));
}

// EWRAM: vrama is exactly full (ColorLut alone takes 64KB), and this
// code is only entered on install and on GBA SWI/vblank, so the EWRAM
// instruction cache covers it (same placement as ExternalPatch).
[[gnu::section(".ewram")]] static Stwi* stwi()
{
    const u32 ptr = *reinterpret_cast<volatile u32*>(activeStwiPtr);
    if (!gameRam(ptr, sizeof(Stwi)))
        return nullptr;
    auto* status = reinterpret_cast<Stwi*>(ptr);
    if (!gameRam(reinterpret_cast<u32>(status->tx), 29 * 4)
        || !gameRam(reinterpret_cast<u32>(status->rx), 29 * 4))
        return nullptr;
    return status;
}

// EWRAM: vrama is exactly full (ColorLut alone takes 64KB), and this
// code is only entered on install and on GBA SWI/vblank, so the EWRAM
// instruction cache covers it (same placement as ExternalPatch).
[[gnu::section(".ewram")]] static bool callbackValid(u32 address)
{
    const u32 pc = address & ~1u;
    return (address & 1) && ((pc >= 0x080000C0 && pc < 0x0A000000) ||
        (pc >= 0x022000C0 && pc < 0x02400000));
}

[[gnu::section(".ewram")]] static u32 toDsCodeAddr(u32 address)
{
    if (address >= ROM_LINEAR_GBA_ADDRESS && address < ROM_LINEAR_END_GBA_ADDRESS)
        return address - ROM_LINEAR_GBA_ADDRESS + ROM_LINEAR_DS_ADDRESS;
    return address;
}

// EWRAM: vrama is exactly full (ColorLut alone takes 64KB), and this
// code is only entered on install and on GBA SWI/vblank, so the EWRAM
// instruction cache covers it (same placement as ExternalPatch).
[[gnu::section(".ewram")]] static bool send(u32 type, u32 recipient, const u32* words = nullptr, unsigned count = 0)
{
    auto& box = gRfuMailbox;
    dc_invalidateRange(&box.outTail, sizeof(Index));
    const u32 head = box.outHead.value;
    const bool isControl = (type == Join || type == Joined || type == Leave);
    const u32 limit = isControl ? kQueueSize : (kQueueSize - 1u);
    if (head - box.outTail.value >= limit)
        return false;

    auto& msg = box.out[head % kQueueSize];
    msg.type = type;
    msg.sender = state.id;
    msg.recipient = recipient;
    msg.length = count;
    for (unsigned i = 0; i < count; ++i)
        msg.words[i] = words[i];
    dc_flushRange(&msg, sizeof(msg));
    box.outHead.value = head + 1;
    dc_flushRange(&box.outHead, sizeof(Index));
    if (type == Leave)
        ldiagWindow(2, 0);
    else if (recipient && recipient == state.peer)
        ldiagWindow(5, 0);
    // Layer 1 of the TX path: what the GBA side asked us to put on air. The
    // driver assigns the Wire sequence later, so seq is 0 here on purpose.
    {
        RfuDiag* d = rfuDiagBlock();
        d->a9.cntTxEnq++;
    }
    return true;
}

static inline void ldiagLatch(u32) {}
[[gnu::section(".ewram")]] static void ldiagDown(u32 reason)
{
    RfuDiag* d = rfuDiagBlock();
    if (d->a9.downReason)
        return;
    d->a9.downReason = reason;
    d->a9.downDelta = (linkMode == 2 && hasCable)
        ? (rs.peer ? rs.tick - rs.lastPeer : 0)
        : (state.peer ? state.tick - state.lastPeer : 0);
    d->a9.downTick = (linkMode == 2 && hasCable) ? rs.tick : state.tick;
    dc_flushRange(&d->a9, 32);
    dc_drainWriteBuffer();
}

[[gnu::section(".ewram")]] static void disconnect(u32 reason)
{
    ldiagDown(reason);
    state.peer = 0;
    state.lost = true;
    state.disconnected = true;
    state.emptyReply = false;
    state.peerLeft = false;
    state.gotPayload = false;
    state.hasPendingTx24 = false;
    state.lastTx24Tick = 0;
    state.payloadRead = state.payloadWrite = 0;
    state.lastTx.length = 0;
}

[[gnu::section(".ewram"), gnu::noinline]] static void sendOnlineTx(bool is24, bool samePayload)
{
    if (!state.peer || !state.lastTx.length)
    {
        state.hasPendingTx24 = false;
        return;
    }
    dc_invalidateRange(&gRfuMailbox.outTail, sizeof(Index));
    const u32 outUsed = gRfuMailbox.outHead.value - gRfuMailbox.outTail.value;
    if (is24)
    {
        if (samePayload && !state.hasPendingTx24 && (outUsed >= 1u || state.tick - state.lastTx24Tick < 3u))
            return;
        if (outUsed < 2u && send(Payload, state.peer, state.lastTx.words, state.lastTx.length))
        {
            state.hasPendingTx24 = false;
            state.lastTx24Tick = state.tick;
        }
        else
            state.hasPendingTx24 = true;
        return;
    }
    if (samePayload && !state.hasPendingTx24 && outUsed >= 2u)
        return;
    if (send(Payload, state.peer, state.lastTx.words, state.lastTx.length))
        state.hasPendingTx24 = false;
    else
        state.hasPendingTx24 = true;
}

// EWRAM: vrama is exactly full (ColorLut alone takes 64KB), and this
// code is only entered on install and on GBA SWI/vblank, so the EWRAM
// instruction cache covers it (same placement as ExternalPatch).
[[gnu::section(".ewram")]] static void reset()
{
    if (state.peer)
        send(Leave, state.peer);
    // The high bits encode this console; the low nibble rotates on reset.
    dc_invalidateLine(&gRfuMailbox);
    state.id = gRfuMailbox.endpoint | (++state.generation & 15);
    state.peer = state.candidate = state.joining = 0;
    state.hosting = state.scanning = state.parent = state.waiting = state.lost = state.emptyReply = state.peerLeft = state.disconnected = state.gotPayload = state.hasPendingTx24 = false;
    state.lastTx24Tick = 0;
    state.event = 0;
    state.payloadRead = state.payloadWrite = 0;
    state.lastTx.length = 0;
    state.advertisement[0] = 0;
}

// EWRAM: vrama is exactly full (ColorLut alone takes 64KB), and this
// code is only entered on install and on GBA SWI/vblank, so the EWRAM
// instruction cache covers it (same placement as ExternalPatch).
[[gnu::section(".ewram")]] static void rs_receive(const Message& msg);
[[gnu::section(".ewram")]] static void receive(const Message& msg)
{
    if (!msg.sender || msg.sender == state.id || msg.length > kWords ||
        (msg.recipient && msg.recipient != state.id))
        return;
    if (state.peer && msg.sender == state.peer)
        state.lastPeer = state.tick;
    if (msg.type == Advertisement)
    {
        if (msg.length == 6) {
            state.candidate = msg.sender;
            state.advertisementAt = state.tick;
            for (unsigned i = 0; i < 6; ++i)
                state.candidateAdvertisement[i] = msg.words[i];
        }
    }
    else if (msg.type == Join)
    {
        if (msg.recipient == state.id &&
            ((state.hosting && !state.peer) || (state.parent && state.peer == msg.sender)) &&
            send(Joined, msg.sender))
        {
            if (!state.peer)
                state.gotPayload = false;
            state.peer = msg.sender;
            state.parent = true;
            state.disconnected = false;
            state.lastPeer = state.tick;
            ldiagWindow(0, 0);
        }
    }
    else if (msg.type == Joined)
    {
        if (msg.recipient == state.id && state.joining == msg.sender)
        {
            state.peer = msg.sender;
            state.joining = 0;
            state.parent = false;
            state.disconnected = false;
            state.gotPayload = false;
            state.lastPeer = state.tick;
            ldiagWindow(0, 0);
        }
    }
    else if (msg.type == Payload)
    {
        if (msg.recipient == state.id && state.peer == msg.sender)
        {
            state.gotPayload = true;
            if (!msg.length)
            {
                if (state.parent && state.waiting)
                    state.emptyReply = true;
            }
            else if (state.payloadWrite - state.payloadRead < kQueueSize)
            {
                state.payloads[state.payloadWrite % kQueueSize] = msg;
                ++state.payloadWrite;
                ldiagWindow(4, 0);
                // A parent null frame still proves the link is active in both
                // directions. A zero-length reply completes the parent's wait
                // immediately instead of stalling for kParentWait.
                if (!state.parent && msg.length == 2 && msg.words[0] == 1 && msg.words[1] == 0xff)
                    send(Payload, state.peer);
            }
        }
    }
    else if (msg.type == Leave)
    {
        if (msg.recipient == state.id && state.peer == msg.sender)
        {
            ldiagWindow(1, 0);
            if (!state.peerLeft)
            {
                state.peerLeft = true;
                state.peerLeftAt = state.tick;
            }
        }
    }
}

// EWRAM: vrama is exactly full (ColorLut alone takes 64KB), and this
// code is only entered on install and on GBA SWI/vblank, so the EWRAM
// instruction cache covers it (same placement as ExternalPatch).
[[gnu::section(".ewram")]] static void pump()
{
    auto& box = gRfuMailbox;
    dc_invalidateRange(&box.inHead, sizeof(Index));
    const u32 end = box.inHead.value;
    u32 tail = box.inTail.value;
    if (end == tail || end - tail > kQueueSize)
        return;
    for (; tail != end; ++tail)
    {
        auto& msg = box.in[tail % kQueueSize];
        dc_invalidateRange(&msg, sizeof(msg));
        if (linkMode == 2 && hasCable)
            rs_receive(msg);
        else
        {
            if (msg.type == Payload && msg.length && msg.recipient == state.id &&
                state.peer == msg.sender &&
                state.payloadWrite - state.payloadRead >= kQueueSize)
                break;
            receive(msg);
        }
    }
    box.inTail.value = tail;
    dc_flushRange(&box.inTail, sizeof(Index));
}

// EWRAM: vrama is exactly full (ColorLut alone takes 64KB), and this
// code is only entered on install and on GBA SWI/vblank, so the EWRAM
// instruction cache covers it (same placement as ExternalPatch).
[[gnu::section(".ewram")]] static unsigned submit(Stwi& status)
{
    const u32 command = status.reqCommand;
    const unsigned count = status.reqLength;
    const u32* args = status.tx + 1;
    u32* result = status.rx + 1;
    unsigned length = 0;
    bool changed = false;
    bool ok = true;
    switch (command)
    {
    case 0x10:
    case 0x3D:
        reset();
        break;
    case 0x11:
        result[length++] = state.peer ? 255 : 0;
        break;
    case 0x13:
        result[length++] = state.id | (state.hosting || (state.peer && state.parent)
            ? 0x01000000 : state.peer ? 0x05010000 : 0);
        break;
    case 0x14:
        result[length++] = state.id;
        if (state.peer)
            result[length++] = state.peer;
        break;
    case 0x16:
        ok = count == 6;
        if (ok)
            for (unsigned i = 0; i < 6; ++i) state.advertisement[i] = args[i];
        break;
    case 0x17:
        ok = count == 1;
        break;
    case 0x19:
        state.hosting = true;
        break;
    case 0x1A:
    case 0x1B:
        if (state.peer && state.parent)
            result[length++] = state.peer;
        if (command == 0x1B)
            state.hosting = false;
        break;
    case 0x1C:
        state.scanning = true;
        break;
    case 0x1D:
    case 0x1E:
        if (state.scanning && state.candidate && state.tick - state.advertisementAt <= kPeerLife)
        {
            result[length++] = state.candidate;
            for (unsigned i = 0; i < 6; ++i) result[length++] = state.candidateAdvertisement[i];
        }
        if (command == 0x1E)
            state.scanning = false;
        if (command == 0x1D)
            ldiagWindow(3, length);
        break;
    case 0x1F:
        ok = count == 1 && !state.peer && (args[0] & 0xffff) == state.candidate;
        if (ok)
        {
            state.hosting = false;
            state.joining = state.candidate;
            state.joinAt = state.tick;
            send(Join, state.joining);
        }
        break;
    case 0x20:
    case 0x21:
        result[length++] = state.peer ? state.id : (state.joining || command == 0x21)
            ? 0x01000000 : 0x02000000;
        if (command == 0x21)
            state.joining = 0;
        break;
    case 0x24:
    case 0x25:
    {
        ok = (state.peer || state.disconnected) && count && count <= kWords;
        if (!ok)
            break;
        const unsigned shift = state.parent ? 0 : 8;
        const unsigned bytes = (args[0] >> shift) & (state.parent ? 0x7F : 0x1F);
        const bool nullFrame = state.parent && count == 1 && args[0] == 1;
        ok = bytes <= (state.parent ? 90 : 16) && (nullFrame || 1 + (bytes + 3) / 4 == count);
        if (!ok)
            break;
        auto& packet = state.lastTx;
        const unsigned newLen = nullFrame ? 2 : count;
        const u32 w0 = bytes << shift;
        bool samePayload = (packet.length == newLen && packet.words[0] == w0);
        for (unsigned i = 1; i < count; ++i)
        {
            if (packet.words[i] != args[i]) samePayload = false;
            packet.words[i] = args[i];
        }
        if (nullFrame)
        {
            if (packet.words[1] != 0xff) samePayload = false;
            packet.words[1] = 0xff;
        }
        packet.length = newLen;
        packet.words[0] = w0;
        if (state.peer && bytes)
        {
            if (gRfuMailbox.online.enabled)
                sendOnlineTx(command == 0x24, samePayload);
            else
            {
                state.hasPendingTx24 = false;
                ok = send(Payload, state.peer, packet.words, packet.length);
            }
        }
        changed = command == 0x25;
        break;
    }
    case 0x26:
        ok = true;
        if (state.payloadRead == state.payloadWrite)
            result[length++] = 0;
        else
        {
            const auto& packet = state.payloads[state.payloadRead++ % kQueueSize];
            for (; length < packet.length; ++length) result[length] = packet.words[length];

        }
        break;
    case 0x27:
        changed = ok = state.peer != 0 || state.disconnected;
        break;
    case 0x30:
        if (count == 1 && (args[0] & 1) && state.peer)
        {
            send(Leave, state.peer);
            disconnect(RFUD_DOWN_LOCAL);
            state.lost = false;
            state.disconnected = false;
            state.waiting = false;
        }
        break;
    case 0x37:
        ok = (state.peer && state.lastTx.length) || state.disconnected;
        if (state.peer && state.lastTx.length)
        {
            if (gRfuMailbox.online.enabled)
                sendOnlineTx(false, false);
            else
                ok = send(Payload, state.peer, state.lastTx.words, state.lastTx.length);
        }
        changed = true;
        break;
    default:
        ok = false;
        break;
    }
    if (ok && changed)
    {
        state.waiting = true;
        state.emptyReply = false;
        state.waitAt = state.tick;
    }
    const u32 ack = ok ? command | 0x80 : 0xee;
    status.rx[0] = 0x99660000 | (length << 8) | ack;
    status.ackLength = length;
    status.ackNext = length + 1;
    status.ackCommand = ack;
    status.error = ok ? 0 : 3;
    status.master = !(ok && changed);
    status.state = status.master ? 4 : 5;
    status.busy = 0;

    return status.reqCallback;
}

[[gnu::section(".ewram")]] static void rs_zeroGLink()
{
    if (!rsGLinkAddr)
        return;
    auto* p = reinterpret_cast<volatile u32*>(rsGLinkAddr);
    for (unsigned i = 0; i < kRsGLinkSize / 4; ++i)
        p[i] = 0;
}

[[gnu::section(".ewram")]] static void rs_reset(bool notifyPeer)
{
    if (notifyPeer && rs.peer)
    {
        if (rs.roundSeq > 1u)
        {
            const unsigned prevSlot = (rs.roundSeq - 1u) & 31u;
            if (rs.myRing[prevSlot][0] == rs.roundSeq - 1u)
                send(Payload, rs.peer, rs.myRing[prevSlot], 5);
        }
        send(Leave, rs.peer);
    }
    if (linkMode == 2)
    {
        dc_invalidateLine(&gRfuMailbox);
        state.id = gRfuMailbox.endpoint | (++state.generation & 15);
    }
    rs.peer = rs.joining = 0;
    rs.parent = false;
    rs.linkState = 0;
    rs.roundSeq = rs.sendSeq = 0;
    rs.txHead = rs.txTail = 0;
    rs.peerLeft = false;
    rs.peerLeftAt = 0;
    for (unsigned i = 0; i < 32; ++i)
    {
        rs.myRing[i][0] = 0;
        rs.peerSeq[i] = 0;
        rs.retxTick[i] = rs.tick - 6u;
    }
}

[[gnu::section(".ewram")]] static void rs_enterEstablished()
{
    rs.linkState = 4;
    rs.roundSeq = 1;
    rs.sendSeq = 1;
    rs.txHead = rs.txTail = 0;
    rs.peerLeft = false;
    rs.peerLeftAt = 0;
    for (unsigned i = 0; i < 32; ++i)
    {
        rs.myRing[i][0] = 0;
        rs.peerSeq[i] = 0;
        rs.retxTick[i] = rs.tick - 6u;
    }
    rs.lastTxTick = rs.tick;
}

[[gnu::section(".ewram")]] static bool rs_canRetx()
{
    auto& box = gRfuMailbox;
    dc_invalidateRange(&box.outTail, sizeof(Index));
    return (box.outHead.value - box.outTail.value) < (kQueueSize - 3u);
}

[[gnu::section(".ewram")]] static void rs_sendReply(unsigned slot)
{
    if (gRfuMailbox.online.enabled)
    {
        if (!rs_canRetx() || rs.tick - rs.retxTick[slot] < 6u)
            return;
    }
    u32 tmp[5];
    tmp[0] = rs.myRing[slot][0] | (gRfuMailbox.online.enabled ? 0x80000000u : 0u);
    for (unsigned i = 1; i < 5; ++i)
        tmp[i] = rs.myRing[slot][i];
    if (send(Payload, rs.peer, tmp, 5))
        rs.retxTick[slot] = rs.tick;
}

[[gnu::section(".ewram")]] static void rs_receive(const Message& msg)
{
    if (!msg.sender || msg.sender == state.id || msg.length > kWords ||
        (msg.recipient && msg.recipient != state.id))
        return;
    if (rs.peer && msg.sender == rs.peer)
        rs.lastPeer = rs.tick;
    if (msg.type == Advertisement)
    {
        if (rs.linkState == 2 && !rs.peer && msg.length == 2 && msg.words[0] == kRsAdvMagic)
        {
            if (state.id < msg.sender)
            {
                rs.joining = msg.sender;
                rs.joinAt = rs.tick;
                send(Join, rs.joining);
            }
        }
    }
    else if (msg.type == Join)
    {
        if (msg.recipient == state.id && rs.linkState == 2 &&
            (!rs.peer || (rs.parent && rs.peer == msg.sender)) &&
            state.id > msg.sender && send(Joined, msg.sender))
        {
            rs.peer = msg.sender;
            rs.parent = true;
            rs.joining = 0;
            rs.lastPeer = rs.tick;
        }
    }
    else if (msg.type == Joined)
    {
        if (msg.recipient == state.id && rs.linkState == 2 && rs.joining == msg.sender)
        {
            rs.peer = msg.sender;
            rs.joining = 0;
            rs.parent = false;
            rs.lastPeer = rs.tick;
        }
    }
    else if (msg.type == Payload)
    {
        if (msg.recipient == state.id && rs.peer == msg.sender)
        {
            if (msg.length == 1 && msg.words[0] == kRsGoMagic)
            {
                if (!rs.parent && rs.linkState == 2)
                    rs_enterEstablished();
            }
            else if (msg.length == 5 || msg.length == 9)
            {
                const u32 rawSeq = msg.words[0];
                const bool isReply = (rawSeq & 0x80000000u) != 0;
                const u32 seq = rawSeq & 0x7FFFFFFFu;
                if (!rs.parent && rs.linkState == 2 && seq >= 1u && seq <= 16u)
                    rs_enterEstablished();
                if (rs.linkState == 4)
                {
                    if (msg.length == 9 && seq > 1u)
                    {
                        const u32 prevSeq = seq - 1u;
                        const s32 prevDiff = static_cast<s32>(prevSeq - rs.roundSeq);
                        if (prevDiff >= 0 && prevDiff < 32)
                        {
                            const unsigned prevSlot = prevSeq & 31u;
                            if (rs.peerSeq[prevSlot] != prevSeq)
                            {
                                for (unsigned i = 0; i < 4; ++i)
                                    rs.peerRing[prevSlot][i] = msg.words[5 + i];
                                rs.peerSeq[prevSlot] = prevSeq;
                            }
                        }
                    }
                    const s32 diff = static_cast<s32>(seq - rs.roundSeq);
                    const unsigned slot = seq & 31u;
                    if (diff >= 0 && diff < 32)
                    {
                        if (rs.peerSeq[slot] != seq)
                        {
                            for (unsigned i = 0; i < 4; ++i)
                                rs.peerRing[slot][i] = msg.words[1 + i];
                            rs.peerSeq[slot] = seq;
                            if (diff > 0 && gRfuMailbox.online.enabled)
                            {
                                const unsigned curSlot = rs.roundSeq & 31u;
                                if (rs.peerSeq[curSlot] != rs.roundSeq && rs.myRing[curSlot][0] == rs.roundSeq)
                                    rs_sendReply(curSlot);
                            }
                        }
                        else if (!isReply && gRfuMailbox.online.enabled && rs.myRing[slot][0] == seq)
                        {
                            rs_sendReply(slot);
                        }
                    }
                    else if (!isReply && diff < 0 && diff >= -16 && rs.myRing[slot][0] == seq)
                    {
                        rs_sendReply(slot);
                    }
                }
            }
        }
    }
    else if (msg.type == Leave)
    {
        if (msg.recipient == state.id && rs.peer == msg.sender)
        {
            if (rs.linkState != 4)
                rs.peer = 0;
            else if (!rs.peerLeft)
            {
                rs.peerLeft = true;
                rs.peerLeftAt = rs.tick;
            }
        }
    }
}

[[gnu::section(".ewram")]] static void rs_vblank()
{
    dc_invalidateLine(&gRfuMailbox);
    if (!gRfuMailbox.endpoint)
        return;
    if (!state.id)
        state.id = gRfuMailbox.endpoint | (++state.generation & 15);
    if (rs.linkState >= 2)
        vm_forcedIrqMask |= 1 << 16;
    ++rs.tick;
    pump();
    if (rs.linkState == 2)
    {
        if (!rs.peer && (rs.tick & 7) == 0)
        {
            u32 adv[2]; adv[0] = kRsAdvMagic; adv[1] = 2u;
            send(Advertisement, 0, adv, 2);
        }
        if (rs.joining && rs.tick - rs.joinAt > kPeerLife)
            rs.joining = 0;
        if (rs.joining && !rs.peer && (rs.tick & 3) == 0)
            send(Join, rs.joining);
    }
    else if (rs.linkState == 4 && rs.peer)
    {
        const unsigned curSlot = rs.roundSeq & 31u;
        const bool curReady = (rs.peerSeq[curSlot] == rs.roundSeq);
        {
            RfuDiag* d = rfuDiagBlock();
            d->a9.lastRx26W0 = rs.roundSeq & 0xFFFFu;
            d->a9.reserved9 = (d->a9.reserved9 & ~1u) | (rs.peer ? 1u : 0u);
        }
        const u32 rsTimeout = gRfuMailbox.online.enabled ? 1800u : kPeerLife;
        if (rs.tick - rs.lastPeer > rsTimeout)
        {
            ldiagDown(RFUD_DOWN_TIMEOUT);
            rs.peer = 0;
            rs.peerLeft = false;
            rfuDiagBlock()->a9.reserved9 &= ~1u;
            dc_flushRange(&rfuDiagBlock()->a9, 64);
            return;
        }
        if (rs.peerLeft && !curReady && rs.tick - rs.peerLeftAt >= 45u)
        {
            rs.peer = 0;
            rs.peerLeft = false;
            return;
        }
        if (rs.parent && rs.roundSeq == 1 && !curReady && (rs.tick & 3) == 0)
        {
            u32 go = kRsGoMagic;
            send(Payload, rs.peer, &go, 1);
        }
        if (rs.sendSeq > rs.roundSeq && !curReady &&
            rs.tick - rs.lastTxTick >= (gRfuMailbox.online.enabled ? 6u : 2u))
        {
            rs.lastTxTick = rs.tick;
            if (rs.myRing[curSlot][0] == rs.roundSeq && (!gRfuMailbox.online.enabled || rs_canRetx()))
                send(Payload, rs.peer, rs.myRing[curSlot], 5);
        }
    }
}

[[gnu::section(".ewram")]] static void rs_fillWindow()
{
    const u32 win = gRfuMailbox.online.enabled ? 12u : 1u;
    unsigned burst = 0;
    while (rs.sendSeq - rs.roundSeq < win && (!gRfuMailbox.online.enabled || burst < 3u))
    {
        const u32 seq = rs.sendSeq;
        u32 tmp[9];
        tmp[0] = seq;
        const bool hasTx = (rs.txHead != rs.txTail);
        if (hasTx)
        {
            const unsigned slot = rs.txTail & 63u;
            for (unsigned i = 0; i < 4; ++i)
                tmp[1 + i] = rs.txQueue[slot][i];
        }
        else
        {
            for (unsigned i = 0; i < 4; ++i)
                tmp[1 + i] = 0;
        }
        unsigned sendLen = 5u;
        if (gRfuMailbox.online.enabled && seq > 1u)
        {
            const u32* prev = rs.myRing[(seq - 1u) & 31u];
            if (prev[0] == seq - 1u)
            {
                for (unsigned i = 0; i < 4; ++i)
                    tmp[5 + i] = prev[1 + i];
                sendLen = 9u;
            }
        }
        if (rs.peer && !send(Payload, rs.peer, tmp, sendLen))
            break;
        u32* dst = rs.myRing[seq & 31u];
        for (unsigned i = 0; i < 5; ++i)
            dst[i] = tmp[i];
        if (hasTx)
            ++rs.txTail;
        ++rs.sendSeq;
        ++burst;
        rs.lastTxTick = rs.tick;
    }
}

[[gnu::section(".ewram")]] static u32 rs_linkMain1(u32* regs)
{
    auto* shouldAdvance = reinterpret_cast<volatile u8*>(regs[0]);
    auto* sendCmd = reinterpret_cast<volatile u16*>(regs[1]);
    auto* recvCmds = reinterpret_cast<volatile u16*>(regs[2]);
    auto* glink = reinterpret_cast<volatile u8*>(rsGLinkAddr);
    pump();
    const u8 adv = *shouldAdvance;
    u8 receivedNothing = 0;

    if (rs.linkState == 0)
    {
        rs_reset(false);
        rs_zeroGLink();
        rs.linkState = 1;
    }
    else if (rs.linkState == 1)
    {
        if (adv == 1)
        {
            rs_reset(false);
            rs_zeroGLink();
            rs.linkState = 2;
            if (linkMode == 2)
            {
                u32 a[2]; a[0] = kRsAdvMagic; a[1] = 2u;
                send(Advertisement, 0, a, 2);
            }
        }
    }
    else if (rs.linkState == 2)
    {
        if (adv == 2)
        {
            rs_reset(true);
            rs_zeroGLink();
            rs.linkState = 0;
        }
        else if (adv == 1 && rs.peer && rs.parent)
        {
            rs_enterEstablished();
            u32 go = kRsGoMagic;
            send(Payload, rs.peer, &go, 1);
        }
    }
    else if (rs.linkState == 4)
    {
        {
            u32 cmd[4];
            u32 any = 0;
            for (unsigned i = 0; i < 4; ++i)
            {
                u32 lo = sendCmd[i * 2];
                u32 hi = sendCmd[i * 2 + 1];
                cmd[i] = lo | (hi << 16);
                any |= cmd[i];
            }
            if (any && static_cast<u8>(rs.txHead - rs.txTail) < 64u)
            {
                const unsigned slot = rs.txHead++ & 63u;
                for (unsigned i = 0; i < 4; ++i)
                {
                    rs.txQueue[slot][i] = cmd[i];
                    sendCmd[i * 2] = 0;
                    sendCmd[i * 2 + 1] = 0;
                }
            }
            rs_fillWindow();
            const unsigned curSlot = rs.roundSeq & 31u;
            if (rs.peerSeq[curSlot] == rs.roundSeq && rs.myRing[curSlot][0] == rs.roundSeq)
            {
                const unsigned mySlot = rs.parent ? 0u : 1u;
                const unsigned peerSlot = 1u - mySlot;
                for (unsigned i = 0; i < 4; ++i)
                {
                    const u32 mw = rs.myRing[curSlot][1 + i];
                    const u32 pw = rs.peerRing[curSlot][i];
                    for (unsigned h = 0; h < 2; ++h)
                    {
                        const u16 m16 = static_cast<u16>(h ? (mw >> 16) : mw);
                        const u16 p16 = static_cast<u16>(h ? (pw >> 16) : pw);
                        const unsigned w = i * 2 + h;
                        if (rsRecvTransposed)
                        {
                            const unsigned b = w * 4;
                            recvCmds[b + mySlot] = m16;
                            recvCmds[b + peerSlot] = p16;
                            recvCmds[b + 2] = 0;
                            recvCmds[b + 3] = 0;
                        }
                        else
                        {
                            recvCmds[mySlot * 8 + w] = m16;
                            recvCmds[peerSlot * 8 + w] = p16;
                            recvCmds[16 + w] = 0;
                            recvCmds[24 + w] = 0;
                        }
                    }
                }
                ++rs.roundSeq;
                rs_fillWindow();
                receivedNothing = 0;
            }
            else
            {
                for (unsigned i = 0; i < 32; ++i)
                    recvCmds[i] = 0;
                receivedNothing = 1;
            }
        }
    }

    *shouldAdvance = 0;
    const u8 playerCount = rs.peer ? 2u : 0u;
    const u8 localId = (rs.peer && !rs.parent) ? 1u : 0u;
    const u8 isMaster = ((rs.linkState == 2 && !rs.peer) || (rs.peer && rs.parent)) ? 8u : 0u;
    glink[0] = isMaster;
    glink[1] = rs.linkState;
    glink[2] = localId;
    glink[3] = playerCount;
    glink[12] = receivedNothing;
    glink[14] = (rs.linkState == 4 && rs.parent) ? 1u : 0u;
    for (unsigned i = 15; i <= 19; ++i)
        glink[i] = 0;

    u32 status = localId | (static_cast<u32>(playerCount) << 2);
    if (isMaster == 8) status |= 0x20u;
    if (rs.linkState == 4) status |= 0x40u;
    if (receivedNothing) status |= 0x100u;
    regs[0] = status;
    return 0;
}
} // namespace

static inline void emitRfuEvent(bool)
{
    vm_emulatedIfImeIe |= 1 << 7;
}

[[gnu::noinline]] static void pollHotkeys()
{
    const u16 k9 = *reinterpret_cast<volatile u16*>(0x04000130);
    const u32 k7 = gRfuMailbox.extKeys;
    const bool lr = (k9 & 0x0300u) == 0;
    const u8 cur = (lr && (k7 & 1u) == 0 ? 1u : 0u) |
                   (lr && (k7 & 2u) == 0 ? 2u : 0u) |
                   (lr && (k9 & 0x0004u) == 0 ? 4u : 0u);
    const u8 edge = cur & static_cast<u8>(~prevCombo);
    prevCombo = cur;

    if (edge & 1u) // L+R+X: toggle RFU wireless adapter
    {
        if (!rsOnly)
        {
            if (linkMode == 1) { reset(); linkMode = 0; }
            else { if (linkMode == 2) rs_reset(true); linkMode = 1; reset(); }
        }
        else
        {
            if (linkMode == 2) rs_reset(true);
            linkMode = 0;
        }
        modeFlash = 0;
        flashTicks = 240;
    }
    else if (edge & 2u) // L+R+Y: toggle virtual cable link
    {
        if (hasCable)
        {
            if (linkMode == 2) { rs_reset(true); linkMode = 0; }
            else { if (linkMode == 1) reset(); linkMode = 2; rs_reset(false); }
        }
        else
        {
            if (linkMode == 1) reset();
            linkMode = 0;
        }
        modeFlash = 0;
        flashTicks = 240;
    }
    else if (edge & 4u) // L+R+Select: toggle Online <-> Local face-to-face mode
    {
        if (gRfuMailbox.online.ssidLen > 0 && gRfuMailbox.online.serverIp != 0)
        {
            if (linkMode == 1) reset();
            else if (linkMode == 2) rs_reset(true);
            dc_invalidateRange(&gRfuMailbox.inHead, sizeof(Index));
            gRfuMailbox.inTail.value = gRfuMailbox.inHead.value;
            dc_flushRange(&gRfuMailbox.inTail, sizeof(Index));
            gRfuMailbox.online.enabled = gRfuMailbox.online.enabled ? 0u : 1u;
            // Flush only Cache Line 0 (ARM9-owned); ARM7 owns Cache Line 1 (stage..rxCount).
            dc_flushRange(&gRfuMailbox.online, 32);
            dc_drainWriteBuffer();
            modeFlash = gRfuMailbox.online.enabled ? 0u : 120u;
            flashTicks = 240;
        }
    }

    if (gRfuMailbox.online.enabled && linkMode != 0)
    {
        dc_invalidateRange(reinterpret_cast<u8*>(&gRfuMailbox.online) + 32, 32);
        if (gRfuMailbox.online.stage < ONL_READY)
            flashTicks = 240; // Stay continuously lit while connecting, then hold 4s once ready
    }
    if (modeFlash)
        --modeFlash;
    if (flashTicks)
    {
        --flashTicks;
        u16 color = 0u;
        if (flashTicks)
        {
            if (modeFlash) color = 0x7C00u; // Blue: switched to Local face-to-face mode
            else if (linkMode == 0) color = 0x001Fu;
            else if (gRfuMailbox.online.enabled && gRfuMailbox.online.stage < ONL_READY)
            {
                const u32 st = gRfuMailbox.online.stage;
                color = (st <= ONL_SCAN) ? 0x7C1Fu     // Magenta: scanning for SSID
                      : (st <= ONL_ASSOC) ? 0x021Fu    // Orange: auth/assoc
                      : (st <= ONL_ARP) ? 0x03FFu      // Yellow: DHCP/ARP
                      : 0x7FFFu;                       // White: relay handshake
            }
            else
                color = (linkMode == 1) ? 0x03E0u : 0x7FE0u;
        }
        *reinterpret_cast<volatile u16*>(0x05000400) = color;
    }
}

extern "C" [[gnu::section(".ewram")]] void rfu_arm7Irq()
{
    if (!enabled)
        return;
    if (linkMode == 2 && hasCable) { pump(); return; }
    if (rsOnly || linkMode != 1 || !state.waiting || state.event)
        return;
    pump();
    if (state.hasPendingTx24)
    {
        sendOnlineTx(false, false);
        if (state.hasPendingTx24)
            return;
    }
    if (state.payloadRead != state.payloadWrite)
    {
        state.event = 0x28;
        state.eventLength = 0;
    }
    else if (state.emptyReply)
    {
        state.emptyReply = false;
        state.event = 0x28;
        state.eventLength = 1;
        state.eventData = 0;
    }
    else
        return;
    emitRfuEvent(false);
}

// EWRAM: vrama is exactly full (ColorLut alone takes 64KB), and this
// code is only entered on install and on GBA SWI/vblank, so the EWRAM
// instruction cache covers it (same placement as ExternalPatch).
extern "C" [[gnu::section(".ewram")]] void rfu_vblank()
{
    if (!enabled)
        return;
    dc_invalidateLine(&gRfuMailbox);
    pollHotkeys();
    if (!gRfuMailbox.endpoint || gRfuMailbox.radioStage != 2)
    {
        dc_invalidateRange(&gRfuMailbox.inHead, sizeof(Index));
        gRfuMailbox.inTail.value = gRfuMailbox.inHead.value;
        dc_flushRange(&gRfuMailbox.inTail, sizeof(Index));
        return;
    }
    if (linkMode == 2 && hasCable)
    {
        rs_vblank();
        return;
    }
    if (rsOnly || linkMode != 1)
        return;
    if (state.peer || state.hosting || state.scanning || state.joining || state.waiting)
        vm_forcedIrqMask |= 1 << 16;

    ++state.tick;
    pump();
    if (state.hasPendingTx24)
        sendOnlineTx(false, false);
    if (state.peerLeft && state.payloadRead == state.payloadWrite &&
        state.tick - state.peerLeftAt >= (state.parent ? kLeaveGrace : 6u))
        disconnect(RFUD_DOWN_LEAVE);
    if (state.hosting && state.advertisement[0] && (state.tick & 7) == 0)
        send(Advertisement, 0, state.advertisement, 6);
    if (state.joining && state.tick - state.joinAt > kPeerLife)
        state.joining = 0;
    if (state.joining && (state.tick & 3) == 0)
        send(Join, state.joining);
    {
        RfuDiag* d = rfuDiagBlock();
        d->a9.reserved9 = (d->a9.reserved9 & ~1u) | (state.peer ? 1u : 0u);
    }
    if (state.peer && state.tick - state.lastPeer > (gRfuMailbox.online.enabled ? 1800u : kPeerLife))
    {
        send(Leave, state.peer);
        disconnect(RFUD_DOWN_TIMEOUT);
        rfuDiagBlock()->a9.reserved9 &= ~1u;
        dc_flushRange(&rfuDiagBlock()->a9, 64);
    }
    if (!state.waiting || state.event || state.hasPendingTx24)
        return;

    bool timedOut = false;
    if (state.lost)
    {
        state.event = 0x29;
        state.eventLength = 1;
        state.eventData = 1;
    }
    else if (state.payloadRead != state.payloadWrite)
    {
        state.event = 0x28;
        state.eventLength = 0;
    }
    else if (state.emptyReply)
    {
        state.emptyReply = false;
        state.event = 0x28;
        state.eventLength = 1;
        state.eventData = 0;
    }
    else if (state.parent && state.peerLeft)
    {
        state.event = 0x28;
        state.eventLength = 0;
    }
    else if (state.tick - state.waitAt >= (gRfuMailbox.online.enabled ? (state.parent ? 5u : 36u) : (state.parent ? kParentWait : kChildWait)))
    {
        timedOut = true;
        state.event = state.parent ? 0x28 : 0x27;
        state.eventLength = state.parent ? 1 : 0;
        state.eventData = 0;
    }
    if (state.event)
        emitRfuEvent(timedOut);
}

// Registers are saved by the SWI entry. A nonzero return is a tail-call
// target. The original guest caller's LR and CPSR are restored by assembly.
// EWRAM: vrama is exactly full (ColorLut alone takes 64KB), and this
// code is only entered on install and on GBA SWI/vblank, so the EWRAM
// instruction cache covers it (same placement as ExternalPatch).
extern "C" [[gnu::section(".ewram")]] u32 rfu_swiDispatch(u32 op, u32* regs)
{
    const u32 pc = regs[15];
    const bool fromCable = rsOnly || (hasCable &&
        ((pc >= ROM_LINEAR_DS_ADDRESS && pc < ROM_LINEAR_DS_ADDRESS + 0x20000u) ||
         (pc >= 0x08000000u && pc < 0x08020000u)));
    if (fromCable)
    {
        if (op == 0x95) { rs_reset(linkMode == 2); rs_zeroGLink(); return 0; }
        if (op == 0x96) { return rs_linkMain1(regs); }
        if (op == 0x97)
        {
            if (emWirelessTypeAddr && *reinterpret_cast<volatile u8*>(emWirelessTypeAddr) == 1)
                return toDsCodeAddr(emRfuGetMpIdAddr) | 1u;
            regs[0] = (rs.peer && !rs.parent) ? 1u : 0u;
            return 0;
        }
        if (op == 0x98) { rs_zeroGLink(); return 0; }
        return 0;
    }
    if (op == 0x99)
    {
        // The original DMA read comes from the SD ROM cache, bypassing the
        // in-memory linear ROM patch. Install the IRQ entry in its RAM copy.
        if (gameRam(regs[2], 0x960))
        {
            auto* entry = reinterpret_cast<u32*>(regs[2]);
            *entry = kSerialIrqInstruction;
            dc_flushRange(entry, sizeof(*entry));
            dc_drainWriteBuffer();
#ifdef GBAR3_HICODE_CACHE_MAPPING
            {
                u32 zero = 0;
                asm volatile("mcr p15, 0, %0, c6, c4, 0" :: "r"(zero));
            }
#endif
            ic_invalidateAll();
        }
        // The replaced DMA status read is overwritten before any use of r0.
        return regs[15] | 1;
    }
    if (op == 0x95)
    {
        reset();
        return 0;
    }
    if (op == 0x96)
    {
        dc_invalidateLine(&gRfuMailbox);
        regs[0] = (linkMode == 1) && (vm_emulatedIfImeIe & 0x8000) && gRfuMailbox.endpoint ? 0x8001 : 0xffffffff;
        return 0;
    }
    auto* status = stwi();
    if (!status)
        return 0;
    if (op == 0x97)
    {
        if (!status->busy || status->reqLength > 28)
            return 0;
        status->tx[0] = 0x99660000 | (status->reqLength << 8) | status->reqCommand;
        regs[0] = status->reqCommand;
        const u32 callback = submit(*status);
        regs[1] = status->error;
        return callbackValid(callback) ? toDsCodeAddr(callback) : 0;
    }

    if (op == 0x98 && state.waiting && state.event && !status->busy && !status->master)
    {
        const u32 event = (state.eventLength << 8) | state.event;
        status->rx[0] = 0x99660000 | event;
        if (state.eventLength)
            status->rx[1] = state.eventData;
        status->state = 0;
        status->master = 1;
        status->reqCommand = state.event;
        status->reqLength = state.eventLength;
        status->reqNext = state.eventLength + 1;
        if (state.event == 0x29)
            state.lost = false;
        state.event = 0;
        state.waiting = false;
        regs[0] = event;
        return callbackValid(status->mscCallback) ? toDsCodeAddr(status->mscCallback) : 0;
    }
    return 0;
}

[[gnu::section(".ewram")]] RfuRadioReport rfu_radioReport()
{
    dc_invalidateLine(&gRfuMailbox);
    const u32 stage = gRfuMailbox.radioStage;
    return {stage, gRfuMailbox.initCode, gRfuMailbox.rfPinsStatus, gRfuMailbox.powerClock};
}

// EWRAM: vrama is exactly full (ColorLut alone takes 64KB), and this
// code is only entered on install and on GBA SWI/vblank, so the EWRAM
// instruction cache covers it (same placement as ExternalPatch).
namespace {
struct GameHooks {
    u32 gameCode;
    u32 stwiPtr;
    u32 regionLo, regionHi, expectedSignature;
    u32 svc99, svc95, svc96, svc97, svc98;
};
constexpr GameHooks kGames[] = {
    { GAMECODE("BPRJ"), 0x03007488, 0x1c30d0, 0x1c76f0, 0x572aa1ae,
      0x1c30ee, 0x1c31e4, 0x1c73c0, 0x1c3ae0, 0x1c3c0c },
    { GAMECODE("BPGJ"), 0x03007488, 0x1c30ac, 0x1c76cc, 0xb8c578fa,
      0x1c30ca, 0x1c31c0, 0x1c739c, 0x1c3abc, 0x1c3be8 },
    { GAMECODE("BPEJ"), 0x03007608, 0x290fa0, 0x295624, 0x1eda8675,
      0x290fbe, 0x2910b4, 0x2952f4, 0x2919b0, 0x291adc },
    { GAMECODE("BPEE"), 0x03007868, 0x2e2a18, 0x2e709c, 0xdc53d687,
      0x2e2a36, 0x2e2b2c, 0x2e6d6c, 0x2e3428, 0x2e3554 },
    { GAMECODE("BPRE"), 0x03007438, 0x1df114, 0x1e37cc, 0x4d9efd15,
      0x1df132, 0x1df228, 0x1e349c, 0x1dfb24, 0x1dfc50 },
    { GAMECODE("BPGE"), 0x03007438, 0x1df0f0, 0x1e37a8, 0xaf87d2f2,
      0x1df10e, 0x1df204, 0x1e3478, 0x1dfb00, 0x1dfc2c },
};

[[gnu::section(".ewram")]] static void patchRom16(u32 offset, u16 val)
{
    if (offset < ROM_LINEAR_SIZE)
    {
        *reinterpret_cast<u16*>(ROM_LINEAR_DS_ADDRESS + offset) = val;
    }
    else
    {
        auto* dst = reinterpret_cast<u16*>(sdc_loadRomBlockForPatching(0x08000000u + offset));
        *dst = val;
        dc_flushRange(dst, sizeof(val));
    }
}

[[gnu::section(".ewram")]] static void patchRom32(u32 offset, u32 val)
{
    if (offset < ROM_LINEAR_SIZE)
    {
        *reinterpret_cast<u32*>(ROM_LINEAR_DS_ADDRESS + offset) = val;
    }
    else
    {
        auto* dst = reinterpret_cast<u32*>(sdc_loadRomBlockForPatching(0x08000000u + offset));
        *dst = val;
        dc_flushRange(dst, sizeof(val));
    }
}
}

[[gnu::section(".ewram")]] unsigned rfu_install(u32 gameCode, u8 revision, bool startActive)
{
    // Clear the shared diagnostics block once per boot, before any RFU traffic
    // exists, so a stale block from a previous run can never be misread.
    {
        static_assert(sizeof(RfuDiag) == 0x280);
        gRfuDiagAddr = reinterpret_cast<u32>(__rfu_diag_start);
        RfuDiag* d = rfuDiagBlock();
        u32* words = reinterpret_cast<u32*>(d);
        for (unsigned i = 0; i < sizeof(RfuDiag) / 4; ++i)
            words[i] = 0;
        d->a7.magic = RFU_DIAG_MAGIC;
        d->a9.reserved9 = 0xAAAA5555u;
        dc_flushRange(d, sizeof(RfuDiag));
        dc_drainWriteBuffer();
        // Announce AFTER zeroing & flushing so ARM7 never sees stale RAM.
        ipc_sendWordDirect(IPC_FIFO_MSG(RFU_DIAG_IPC_CHANNEL, gRfuDiagAddr >> 5));
    }
    gRfuDiagCalled = 0x52465521;
    gRfuDiagGameCode = gameCode;
    gRfuDiagRevision = revision;
    dc_flushRange(&gRfuDiagCalled, 32);
    dc_drainWriteBuffer();
    if (gameCode == GAMECODE("AXVJ") || gameCode == GAMECODE("AXPJ") ||
        gameCode == GAMECODE("AXVE") || gameCode == GAMECODE("AXPE"))
    {
        struct RsCfg { u16 dis, lm1, gmp, ena, lm2, bl2; u32 sig, gl; };
        static constexpr RsCfg kRs[2] = {
            // US 1.2 (AXVE/AXPE) & US-1.2-base CHS Ruby/Sapphire (AXVJ/AXPJ)
            { 0x871c, 0x8848, 0x7e5c, 0x877c, 0x762c, 0xfc16, 0x7a6ef38bu, 0x03003070u },
            // JP 1.0/1.1 (AXVJ/AXPJ) & JP-1.1-base CHS Ruby/Sapphire
            { 0x5d28, 0x5e54, 0x5538, 0x5d88, 0x4d20, 0xfc0a, 0x754a5df3u, 0x03002fe0u },
        };
        const auto* bytes = reinterpret_cast<const u8*>(ROM_LINEAR_DS_ADDRESS);
        for (const auto& c : kRs)
        {
            u32 sig = 2166136261u;
            for (unsigned i = c.lm1; i < static_cast<unsigned>(c.lm1) + 0x12au; ++i)
                sig = (sig ^ bytes[i]) * 16777619u;
            if (sig == c.sig)
            {
                patchRom16(c.dis, 0xdf95); // DisableSerial
                patchRom16(c.lm1, 0xdf96); // LinkMain1
                patchRom16(c.gmp, 0xdf97); // GetMultiplayerId
                patchRom16(c.ena, 0xdf98); // EnableSerial
                patchRom16(c.lm2, 0xf000); // LinkMain2: bl GetMultiplayerId
                patchRom16(c.lm2 + 2, c.bl2);
                patchRom32(c.lm2 + 4, 0x46c046c0u); // nop; nop
                auto& box = gRfuMailbox;
                box.extKeys = 0xFFFFu;
                box.magic = kMailboxMagic;
                dc_flushRange(&box, sizeof(box));
                dc_drainWriteBuffer();
                ipc_sendWordDirect(IPC_FIFO_MSG(IPC_CHANNEL_RFU, reinterpret_cast<u32>(&box) >> 5));
                rsOnly = true;
                hasCable = true;
                rsRecvTransposed = true;
                rsGLinkAddr = c.gl;
                emWirelessTypeAddr = 0;
                emRfuGetMpIdAddr = 0;
                linkMode = startActive ? 2u : 0u;
                enabled = true;
                gRfuDiagResult = 3;
                return 3;
            }
        }
    }
    if (revision != 0)
    {
        gRfuDiagResult = 1;
        return 1;
    }
    const GameHooks* game = nullptr;
    for (const auto& candidate : kGames)
        if (candidate.gameCode == gameCode)
            game = &candidate;
    if (!game)
    {
        gRfuDiagResult = 1;
        return 1;
    }
    u32 signature = 2166136261;
    if (game->regionHi <= ROM_LINEAR_SIZE)
    {
        const auto* bytes = reinterpret_cast<const u8*>(ROM_LINEAR_DS_ADDRESS);
        for (unsigned i = game->regionLo; i < game->regionHi; ++i)
            signature = (signature ^ bytes[i]) * 16777619;
    }
    else
    {
        for (unsigned pos = game->regionLo; pos < game->regionHi; )
        {
            const auto* blk = reinterpret_cast<const u8*>(sdc_getRomBlock(0x08000000u + pos));
            unsigned off = pos & SDC_BLOCK_MASK;
            unsigned chunk = SDC_BLOCK_SIZE - off;
            if (pos + chunk > game->regionHi)
                chunk = game->regionHi - pos;
            for (unsigned i = 0; i < chunk; ++i)
                signature = (signature ^ blk[off + i]) * 16777619;
            pos += chunk;
        }
    }
    gRfuDiagSignature = signature;
    dc_flushRange(&gRfuDiagSignature, 4);
    dc_drainWriteBuffer();
    if (signature != game->expectedSignature)
    {
        gRfuDiagResult = 2;
        return 2;
    }
    activeStwiPtr = game->stwiPtr;
    patchRom16(game->svc99, 0xdf99);
    patchRom16(game->svc95, 0xdf95);
    patchRom16(game->svc96, 0xdf96);
    patchRom16(game->svc97, 0xdf97);
    patchRom32(game->svc98, kSerialIrqInstruction);

    auto& box = gRfuMailbox;
    box.extKeys = 0xFFFFu;
    box.magic = kMailboxMagic;
    dc_flushRange(&box, sizeof(box));
    dc_drainWriteBuffer();
    ipc_sendWordDirect(IPC_FIFO_MSG(IPC_CHANNEL_RFU, reinterpret_cast<u32>(&box) >> 5));
    rsOnly = false;
    hasCable = false;
    rsRecvTransposed = false;
    rsGLinkAddr = 0;
    emWirelessTypeAddr = 0;
    emRfuGetMpIdAddr = 0;
    {
        struct CableCfg { u32 code; u16 dis, lm1, gmp, ena, lm2, bl2, gsi, pad; u32 gl, wt, rmp; };
        static constexpr CableCfg kCable[6] = {
            { GAMECODE("BPEJ"), 0xaff8, 0xb0f4, 0xa02c, 0xb050, 0x95b8, 0xfd38, 0xadc4, 0, 0x03003210u, 0x0300319cu, 0x0800ffd0u },
            { GAMECODE("BPEE"), 0xb53c, 0xb638, 0xa468, 0xb594, 0x9a1c, 0xfd24, 0xb2e8, 0, 0x03003170u, 0x030030fcu, 0x080104d0u },
            { GAMECODE("BPRJ"), 0xac7c, 0xad78, 0x9e24, 0xacd4, 0x9510, 0xfc88, 0xaa54, 0, 0x03003ff0u, 0x03003f7cu, 0x080fb534u },
            { GAMECODE("BPGJ"), 0xac7c, 0xad78, 0x9e24, 0xacd4, 0x9510, 0xfc88, 0xaa54, 0, 0x03003ff0u, 0x03003f7cu, 0x080fb50cu },
            { GAMECODE("BPRE"), 0xb29c, 0xb398, 0xa404, 0xb2f4, 0x9aec, 0xfc8a, 0xb054, 0, 0x03003fb0u, 0x03003f3cu, 0x080fa4c8u },
            { GAMECODE("BPGE"), 0xb29c, 0xb398, 0xa404, 0xb2f4, 0x9aec, 0xfc8a, 0xb054, 0, 0x03003fb0u, 0x03003f3cu, 0u },
        };
        for (const auto& c : kCable)
        {
            if (c.code == gameCode &&
                *reinterpret_cast<const u16*>(ROM_LINEAR_DS_ADDRESS + c.dis) == 0xb500u &&
                *reinterpret_cast<const u16*>(ROM_LINEAR_DS_ADDRESS + c.lm1) == 0xb5f0u)
            {
                u32 rmp = c.rmp;
                if (!rmp)
                {
                    const u16 h1 = *reinterpret_cast<const u16*>(ROM_LINEAR_DS_ADDRESS + c.gmp + 0x1cu);
                    const u16 h2 = *reinterpret_cast<const u16*>(ROM_LINEAR_DS_ADDRESS + c.gmp + 0x1eu);
                    if ((h1 & 0xF800u) == 0xF000u && (h2 & 0xF800u) == 0xF800u)
                    {
                        u32 imm = (static_cast<u32>(h1 & 0x7FFu) << 12) | (static_cast<u32>(h2 & 0x7FFu) << 1);
                        if (imm & (1u << 22)) imm |= 0xFF800000u;
                        rmp = 0x08000000u + c.gmp + 0x20u + imm;
                    }
                }
                if (!rmp)
                    break;
                patchRom16(c.dis, 0xdf95);
                patchRom16(c.lm1, 0xdf96);
                patchRom16(c.gmp, 0xdf97);
                patchRom16(c.ena, 0xdf98);
                patchRom16(c.lm2, 0xf000);
                patchRom16(c.lm2 + 2, c.bl2);
                patchRom32(c.lm2 + 4, 0x46c046c0u);
                if (*reinterpret_cast<const u16*>(ROM_LINEAR_DS_ADDRESS + c.gsi) == 0x4802u)
                    patchRom32(c.gsi, 0x47702000u); // GetSioMultiSi: movs r0, #0; bx lr
                hasCable = true;
                rsGLinkAddr = c.gl;
                emWirelessTypeAddr = c.wt;
                emRfuGetMpIdAddr = rmp;
                break;
            }
        }
    }
    linkMode = startActive ? 1u : 0u;
    enabled = true;
    gRfuDiagResult = 3;
    return 3;
}

[[gnu::section(".ewram")]] void rfu_setOnlineConfig(const char* ssid, u16 ssidLen, u32 serverIp, u16 serverPort, u32 roomId, bool startOnline)
{
    auto& o = gRfuMailbox.online;
    o.enabled = 0;
    if (!ssid || !ssidLen || !serverIp)
        return;
    if (ssidLen > 32) ssidLen = 32;
    o.serverIp = serverIp;
    o.roomId = roomId;
    o.serverPort = serverPort ? serverPort : 37373;
    o.ssidLen = ssidLen;
    for (unsigned i = 0; i < 32; ++i)
        o.ssid[i] = i < ssidLen ? ssid[i] : 0;
    o.stage = ONL_OFF;
    o.myIp = 0;
    o.peers = 0;
    o.rxCount = 0;
    o.enabled = startOnline ? 1u : 0u;
}
