// Minimal Wi-Fi transport for the GBA RFU/Cable adapter using the NTR radio.
// Supports both local ad-hoc raw 802.11 frames (v1.3 default) and optional
// infrastructure Open-AP + minimal DHCP/ARP + UDP relay mode (v1.4 online).
//
// Hardware init sequences adapted from BlocksDS DSWifi MIT sources
// (source/arm7/ntr/{setup,baseband,rf,mac}.c). See LICENSE_DSWIFI.txt.

#include "common.h"
#include <string.h>
#include <libtwl/sys/sysPower.h>
#include <libtwl/sys/swi.h>
#include <libtwl/spi/spiFlash.h>
#include "LinkWifiRegs.h"
#include "LinkWifiFlash.h"
#include "LinkWifi.h"
#include "RfuDiag.h"

#define MM3218_CCA                          0x13
#define MM3218_EXT_GAIN                     0x1E
#define MM3218_ENERGY_DETECTION_THRESHOLD   0x35

#define LINK_TXBUF_OFFSET       0x0000
#define LINK_RXBUF_START        0x4C00
#define LINK_RXBUF_END          0x5F60

#define HDR_TX_SIZE             12
#define HDR_RX_SIZE             12

// Online stages (must match OnlineStage in RfuMailbox.h)
#define ONL_OFF         0u
#define ONL_SCAN        1u
#define ONL_AUTH        2u
#define ONL_ASSOC       3u
#define ONL_DHCP_DISC   4u
#define ONL_DHCP_REQ    5u
#define ONL_ARP         6u
#define ONL_HANDSHAKE   7u
#define ONL_READY       8u

#define G3_HDR_LEN      12u
#define G3_ECHO_REQ     1u
#define G3_ECHO_ACK     2u
#define G3_DATA         3u
#define G3_PING         4u
#define G3_PONG         5u

// Fixed locally administered BSSID for local face-to-face mode.
static const u16 sLinkBssid[3] = { 0x4702, 0x5252, 0x5546 };
static const u16 sBcastMac[3]  = { 0xFFFF, 0xFFFF, 0xFFFF };

u16 gLinkWifiMac[3];
static u8 sFlash[0x200];
static int sChData5;
static enum LwifiInitCode sInitError;
static bool sRestoreWifiMode;
static u16 sPreviousWifiMode;
static lwifi_rx_func_t sRxFunc;
static u16 sRxBuf[320]; // 640 bytes (fits Beacons + DHCP Offer/ACK)

// Online mode state
static bool sOnlineMode;
static struct LwifiOnlineCfg sOnlCfg;
static u32 sOnlStage;
static u32 sOnlVBlank;
static u32 sOnlNextAction;
static u32 sOnlLastAlive;
static u32 sOnlRetries;
static u8 sScanCh;
static u8 sApCh;
static u16 sApBssid[3];
static u16 sGwMac[3];
static u32 sMyIp;
static u32 sGwIp;
static u32 sSubnetMask;
static u32 sDhcpSrvIp;
static u32 sNextHopIp;
static u32 sDhcpXid;
static u16 sLocalPort;
static u16 sClientId;
static u16 sIpId;
static u16 sG3Seq;
static u32 sOnlRxCount;
static bool sArpReplyPending;
static u16 sArpTargetMac[3];
static u32 sArpTargetIp;
static u8 sTxScratch[400];

static inline u8 flashByte(u32 a) { return a < sizeof(sFlash) ? sFlash[a] : 0; }
static u32 flashBytes(u32 a, int n)
{
    u32 v = 0;
    for (int i = 0; i < n; i++)
        v |= flashByte(a + i) << (i * 8);
    return v;
}
static inline u16 flashHWord(u32 a) { return flashBytes(a, 2); }

static inline u16 rdBe16(const u8* p) { return (u16)((p[0] << 8) | p[1]); }
static inline void wrBe16(u8* p, u16 v) { p[0] = (u8)(v >> 8); p[1] = (u8)(v & 0xFF); }
static inline u32 rdLe32(const u8* p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static inline u16 rdLe16(const u8* p) { return (u16)(p[0] | (p[1] << 8)); }
static inline void wrLe32(u8* p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
static inline void wrLe16(u8* p, u16 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }

static u16 ipChecksum(const u8* buf, u32 len)
{
    u32 sum = 0;
    for (u32 i = 0; i < len; i += 2)
        sum += rdBe16(buf + i);
    while (sum >> 16)
        sum = (sum & 0xFFFFu) + (sum >> 16);
    return (u16)(~sum);
}

static bool waitReady(volatile u16* busy, enum LwifiInitCode code)
{
    for (unsigned retries = 0; retries < 0x2710; ++retries)
        if (!(*busy & 1))
            return true;
    sInitError = code;
    return false;
}

static int bbRead(int addr)
{
    if (sInitError || !waitReady(&W_BB_BUSY, LWIFI_BB_READ_BEFORE))
        return 0;
    W_BB_CNT = addr | 0x6000;
    return waitReady(&W_BB_BUSY, LWIFI_BB_READ_AFTER) ? W_BB_READ : 0;
}

static void bbWrite(int addr, int value)
{
    if (sInitError || !waitReady(&W_BB_BUSY, LWIFI_BB_WRITE_BEFORE))
        return;
    W_BB_WRITE = value;
    W_BB_CNT = addr | 0x5000;
    waitReady(&W_BB_BUSY, LWIFI_BB_WRITE_AFTER);
}

static void rfWrite(u32 data)
{
    if (sInitError || !waitReady(&W_RF_BUSY, LWIFI_RF_WRITE_BEFORE))
        return;
    W_RF_DATA1 = data;
    W_RF_DATA2 = data >> 16;
    waitReady(&W_RF_BUSY, LWIFI_RF_WRITE_AFTER);
}

static void rfWriteType3(int index, int value)
{
    rfWrite((value & 0xFF) | ((index & 0xFF) << 8) | (0x5 << 16));
}

static void rfInit(void)
{
    W_CONFIG_146 = flashHWord(F_WIFI_CFG_044);
    W_CONFIG_148 = flashHWord(F_WIFI_CFG_046);
    W_CONFIG_14A = flashHWord(F_WIFI_CFG_048);
    W_CONFIG_14C = flashHWord(F_WIFI_CFG_04A);
    W_CONFIG_120 = flashHWord(F_WIFI_CFG_04C);
    W_CONFIG_122 = flashHWord(F_WIFI_CFG_04E);
    W_CONFIG_154 = flashHWord(F_WIFI_CFG_050);
    W_CONFIG_144 = flashHWord(F_WIFI_CFG_052);
    W_CONFIG_130 = flashHWord(F_WIFI_CFG_054);
    W_CONFIG_132 = flashHWord(F_WIFI_CFG_056);
    W_CONFIG_140 = flashHWord(F_WIFI_CFG_058);
    W_CONFIG_142 = flashHWord(F_WIFI_CFG_05A);
    W_POWER_TX   = flashHWord(F_WIFI_CFG_POWER_TX);
    W_CONFIG_124 = flashHWord(F_WIFI_CFG_05E);
    W_CONFIG_128 = flashHWord(F_WIFI_CFG_060);
    W_CONFIG_150 = flashHWord(F_WIFI_CFG_062);

    int numEntries = flashByte(F_RF_NUM_OF_ENTRIES);
    int entryBits = flashByte(F_RF_BITS_PER_ENTRY);
    int entryBytes = ((entryBits & 0x3F) + 7) / 8;
    if (entryBytes > 4)
        entryBytes = 4;
    W_RF_CNT = ((entryBits >> 7) << 8) | (entryBits & 0x7F);

    int chip = flashByte(F_RF_CHIP_TYPE);
    int j = 0xCE;
    if (chip == 3)
    {
        for (int i = 0; i < numEntries; i++)
            rfWriteType3(i, flashByte(j++));
    }
    else
    {
        for (int i = 0; i < numEntries; i++)
        {
            u32 v = flashBytes(j, entryBytes);
            rfWrite(v);
            j += entryBytes;
            if (chip == 2 && (v >> 18) == 9)
                sChData5 = v & ~0x7C00;
        }
    }
}

static void setChannel(int channel)
{
    if (channel < 1 || channel > 13)
        channel = 1;
    switch (flashByte(F_RF_CHIP_TYPE))
    {
        case 2:
        case 5:
        {
            rfWrite(flashBytes(F_T2_RF_CHANNEL_CFG1 + (channel - 1) * 6, 3));
            rfWrite(flashBytes(F_T2_RF_CHANNEL_CFG1 + 3 + (channel - 1) * 6, 3));
            swi_waitByLoop(12583); // 1.5 ms
            if ((sChData5 & (1 << 16)) == 0)
            {
                bbWrite(MM3218_EXT_GAIN, flashByte(F_T2_BB_CHANNEL_CFG + (channel - 1)));
            }
            else if ((sChData5 & (1 << 15)) == 0)
            {
                int n = flashByte(F_T2_RF_CHANNEL_CFG2 + (channel - 1)) & 0x1F;
                rfWrite(sChData5 | (n << 10));
            }
            break;
        }
        case 3:
        {
            int addr = 0xCE + flashByte(F_RF_NUM_OF_ENTRIES);
            int numBb = flashByte(addr);
            int numRf = flashByte(F_UNKNOWN_043);
            addr++;
            for (int i = 0; i < numBb; i++)
            {
                bbWrite(flashByte(addr), flashByte(addr + channel));
                addr += 15;
            }
            for (int i = 0; i < numRf; i++)
            {
                rfWriteType3(flashByte(addr), flashByte(addr + channel));
                addr += 15;
            }
            swi_waitByLoop(12583);
            break;
        }
    }
}

static void macInit(void)
{
    W_MODE_RST      = 0;
    W_TXSTATCNT     = 0;
    W_X_00A         = 0;
    W_IE            = 0;
    W_IF            = 0xFFFF;
    W_CONFIG_254    = 0;
    W_TXBUF_RESET   = 0xFFFF;
    W_TXBUF_BEACON  = 0;
    W_AID_FULL      = 0;
    W_AID_LOW       = 0;
    W_US_COUNTCNT   = 0;
    W_US_COMPARECNT = 0;
    W_CMD_COUNTCNT  = 1;
    W_CONFIG_0EC    = 0x3F03;
    W_X_1A2         = 1;
    W_X_1A0         = 0;
    W_PRE_BEACON    = 0x0800;
    W_PREAMBLE      = 1;
    W_PREAMBLE     &= ~6;
    W_CONFIG_140    = flashHWord(F_WIFI_CFG_058) + 0x202; // 1 Mbit/s, long preamble
    W_CONFIG_0D4    = 3;
    W_CONFIG_0D8    = 4;
    W_RX_LEN_CROP   = 0x0602;
    W_TXBUF_GAPDISP = 0;
}

static void readRx(u32 base, u16* dst, int length)
{
    u32 end = W_RXBUF_END & 0x1FFE;
    u32 begin = W_RXBUF_BEGIN & 0x1FFE;
    for (int i = 0; i < length; i += 2)
    {
        u32 a = base + i;
        if (a >= end)
            a -= end - begin;
        *dst++ = W_MACMEM(a);
    }
}

static u32 sTxTag;
static u32 sTxType;
static bool sTxPending;

// Raw 802.11 TX helper (works for both mgmt and data frames).
static bool sendRaw80211(u16 fc, const u16* a1, const u16* a2, const u16* a3,
                         const u8* body, u32 bodyLen, u16 rateCode)
{
    if (W_TXBUSY & (1 << 3))
        return false;
    u32 frameLength = 24 + bodyLen + 4; // + fcs
    u32 a = LINK_TXBUF_OFFSET;
    W_MACMEM(a + 0) = 0;
    W_MACMEM(a + 2) = 0;
    W_MACMEM(a + 4) = 0;
    W_MACMEM(a + 6) = 0;
    W_MACMEM(a + 8) = rateCode;
    W_MACMEM(a + 10) = (u16)frameLength;
    a += HDR_TX_SIZE;

    W_MACMEM(a + 0) = fc;
    W_MACMEM(a + 2) = 0;
    for (int i = 0; i < 3; i++)
    {
        W_MACMEM(a + 4 + i * 2) = a1[i];
        W_MACMEM(a + 10 + i * 2) = a2[i];
        W_MACMEM(a + 16 + i * 2) = a3[i];
    }
    W_MACMEM(a + 22) = 0;
    a += 24;

    for (u32 i = 0; i < bodyLen; i += 2)
    {
        u16 w = body[i];
        if (i + 1 < bodyLen)
            w |= (u16)(body[i + 1] << 8);
        W_MACMEM(a + i) = w;
    }

    W_TX_RETRYLIMIT = sOnlineMode ? 0x0F0F : 0x0707;
    W_TXBUF_LOC3 = 0x8000 | (LINK_TXBUF_OFFSET >> 1);
    W_TXREQ_SET = 0x000D;
    return true;
}

static void setOnlineStage(u32 st)
{
    sOnlStage = st;
    sOnlRetries = 0;
    sOnlNextAction = sOnlVBlank;
    if (sOnlCfg.stageOut)
        *sOnlCfg.stageOut = st;
}

static bool sendProbeReq(void)
{
    u8* p = sTxScratch;
    u32 n = 0;
    p[n++] = 0; // IE 0: SSID
    p[n++] = (u8)sOnlCfg.ssidLen;
    memcpy(p + n, sOnlCfg.ssid, sOnlCfg.ssidLen);
    n += sOnlCfg.ssidLen;
    // IE 1: Supported Rates (1, 2, 5.5, 11 Mbps)
    p[n++] = 1; p[n++] = 4;
    p[n++] = 0x82; p[n++] = 0x84; p[n++] = 0x0B; p[n++] = 0x16;
    return sendRaw80211(0x0040, sBcastMac, gLinkWifiMac, sBcastMac, p, n, 0x0A);
}

static bool sendAuthReq(void)
{
    u8 body[6] = { 0x00, 0x00, 0x01, 0x00, 0x00, 0x00 }; // Open, seq=1, status=0
    return sendRaw80211(0x00B0, sApBssid, gLinkWifiMac, sApBssid, body, 6, 0x0A);
}

static bool sendAssocReq(void)
{
    u8* p = sTxScratch;
    u32 n = 0;
    p[n++] = 0x01; p[n++] = 0x00; // Capability: ESS (Long Preamble)
    p[n++] = 0x0A; p[n++] = 0x00; // Listen interval: 10
    p[n++] = 0;
    p[n++] = (u8)sOnlCfg.ssidLen;
    memcpy(p + n, sOnlCfg.ssid, sOnlCfg.ssidLen);
    n += sOnlCfg.ssidLen;
    p[n++] = 1; p[n++] = 4;
    p[n++] = 0x82; p[n++] = 0x84; p[n++] = 0x0B; p[n++] = 0x16;
    return sendRaw80211(0x0000, sApBssid, gLinkWifiMac, sApBssid, p, n, 0x0A);
}

static bool sendArpPacket(u16 oper, const u16* dstEth, const u16* tha, u32 tpa)
{
    u8* p = sTxScratch;
    // LLC/SNAP EtherType 0x0806 (ARP)
    p[0] = 0xAA; p[1] = 0xAA; p[2] = 0x03; p[3] = 0; p[4] = 0; p[5] = 0;
    p[6] = 0x08; p[7] = 0x06;
    u8* arp = p + 8;
    wrBe16(arp + 0, 1);      // Ethernet
    wrBe16(arp + 2, 0x0800); // IPv4
    arp[4] = 6; arp[5] = 4;
    wrBe16(arp + 6, oper);
    memcpy(arp + 8, gLinkWifiMac, 6);
    memcpy(arp + 14, &sMyIp, 4);
    memcpy(arp + 18, tha, 6);
    memcpy(arp + 24, &tpa, 4);
    return sendRaw80211(0x0108, sApBssid, gLinkWifiMac, dstEth, p, 8 + 28, 0x0A);
}

static bool sendUdpPacket(const u16* dstEth, u32 srcIp, u32 dstIp,
                          u16 srcPort, u16 dstPort,
                          const u8* payload, u32 payloadLen, u16 rateCode)
{
    if (8 + 20 + 8 + payloadLen > sizeof(sTxScratch))
        return false;
    u8* p = sTxScratch;
    // LLC/SNAP EtherType 0x0800 (IPv4)
    p[0] = 0xAA; p[1] = 0xAA; p[2] = 0x03; p[3] = 0; p[4] = 0; p[5] = 0;
    p[6] = 0x08; p[7] = 0x00;

    u8* ip = p + 8;
    u16 totalLen = (u16)(20 + 8 + payloadLen);
    ip[0] = 0x45; ip[1] = 0;
    wrBe16(ip + 2, totalLen);
    wrBe16(ip + 4, ++sIpId);
    ip[6] = 0; ip[7] = 0;
    ip[8] = 64; ip[9] = 17; // UDP
    ip[10] = 0; ip[11] = 0;
    memcpy(ip + 12, &srcIp, 4);
    memcpy(ip + 16, &dstIp, 4);
    wrBe16(ip + 10, ipChecksum(ip, 20));

    u8* udp = ip + 20;
    wrBe16(udp + 0, srcPort);
    wrBe16(udp + 2, dstPort);
    wrBe16(udp + 4, (u16)(8 + payloadLen));
    udp[6] = 0; udp[7] = 0; // UDP checksum optional in IPv4

    if (payloadLen && payload != udp + 8)
        memcpy(udp + 8, payload, payloadLen);

    return sendRaw80211(0x0108, sApBssid, gLinkWifiMac, dstEth, p, 8 + totalLen, rateCode);
}

static bool sendDhcp(bool isRequest)
{
    u8* dhcp = sTxScratch + 8 + 20 + 8;
    memset(dhcp, 0, 280);
    dhcp[0] = 1; // BOOTREQUEST
    dhcp[1] = 1; // Ethernet
    dhcp[2] = 6; // HLEN
    memcpy(dhcp + 4, &sDhcpXid, 4);
    dhcp[10] = 0x80; dhcp[11] = 0x00; // Broadcast flag
    memcpy(dhcp + 28, gLinkWifiMac, 6);
    // Magic cookie
    dhcp[236] = 99; dhcp[237] = 130; dhcp[238] = 83; dhcp[239] = 99;
    u32 o = 240;
    dhcp[o++] = 53; dhcp[o++] = 1; dhcp[o++] = isRequest ? 3 : 1;
    if (isRequest)
    {
        dhcp[o++] = 50; dhcp[o++] = 4; memcpy(dhcp + o, &sMyIp, 4); o += 4;
        if (sDhcpSrvIp)
        {
            dhcp[o++] = 54; dhcp[o++] = 4; memcpy(dhcp + o, &sDhcpSrvIp, 4); o += 4;
        }
    }
    dhcp[o++] = 55; dhcp[o++] = 2; dhcp[o++] = 1; dhcp[o++] = 3; // Mask + Router
    dhcp[o++] = 255;
    if (o & 1) dhcp[o++] = 0;
    return sendUdpPacket(sBcastMac, 0, 0xFFFFFFFFu, 68, 67, dhcp, o, 0x0A);
}

static bool sendG3Packet(u8 msgType, const void* payload, u32 payloadLen, u16 rateCode)
{
    if (G3_HDR_LEN + payloadLen > 320)
        return false;
    u8* g3 = sTxScratch + 8 + 20 + 8;
    g3[0] = 'G'; g3[1] = '3';
    g3[2] = 1;
    g3[3] = msgType;
    wrLe32(g3 + 4, sOnlCfg.roomId);
    wrLe16(g3 + 8, sClientId);
    wrLe16(g3 + 10, ++sG3Seq);
    if (payloadLen)
        memcpy(g3 + G3_HDR_LEN, payload, payloadLen);
    return sendUdpPacket(sGwMac, sMyIp, sOnlCfg.serverIp, sLocalPort, sOnlCfg.serverPort,
                         g3, G3_HDR_LEN + payloadLen, rateCode);
}

static void handleOnlineFrame(const u16* buf, int frameLen)
{
    const u16 fc = buf[0];
    const u16 typeSubtype = fc & 0x00FCu;

    // 1. Management frames
    if ((fc & 0x000Cu) == 0x0000u)
    {
        if (sOnlStage == ONL_SCAN && (typeSubtype == 0x0080u || typeSubtype == 0x0050u))
        {
            if (frameLen < 24 + 12) return;
            const u8* body = (const u8*)&buf[12];
            const u16 cap = rdLe16(body + 10);
            if (cap & 0x0010u) return; // Skip encrypted APs (Privacy=1)
            const u8* ie = body + 12;
            const u8* end = ((const u8*)buf) + frameLen;
            bool ssidOk = false;
            u8 foundCh = sScanCh;
            while (ie + 2 <= end)
            {
                u8 id = ie[0], len = ie[1];
                if (ie + 2 + len > end) break;
                if (id == 0 && len == sOnlCfg.ssidLen &&
                    memcmp(ie + 2, sOnlCfg.ssid, len) == 0)
                    ssidOk = true;
                else if (id == 3 && len == 1 && ie[2] >= 1 && ie[2] <= 13)
                    foundCh = ie[2];
                ie += 2 + len;
            }
            if (ssidOk)
            {
                sApBssid[0] = buf[8]; sApBssid[1] = buf[9]; sApBssid[2] = buf[10];
                sApCh = foundCh;
                setChannel(sApCh);
                W_BSSID[0] = sApBssid[0]; W_BSSID[1] = sApBssid[1]; W_BSSID[2] = sApBssid[2];
                setOnlineStage(ONL_AUTH);
            }
            return;
        }
        // Filter remaining mgmt frames by our AP BSSID
        if (!(buf[8] == sApBssid[0] && buf[9] == sApBssid[1] && buf[10] == sApBssid[2]))
            return;
        if (sOnlStage == ONL_AUTH && typeSubtype == 0x00B0u && frameLen >= 24 + 6)
        {
            const u8* body = (const u8*)&buf[12];
            if (rdLe16(body + 2) == 2 && rdLe16(body + 4) == 0)
                setOnlineStage(ONL_ASSOC);
        }
        else if (sOnlStage == ONL_ASSOC && typeSubtype == 0x0010u && frameLen >= 24 + 6)
        {
            const u8* body = (const u8*)&buf[12];
            if (rdLe16(body + 2) == 0)
            {
                u16 aid = rdLe16(body + 4) & 0x3FFFu;
                W_AID_FULL = aid | 0xC000u;
                W_AID_LOW = aid & 0x07FFu;
                W_RXFILTER = RXFILTER_MGMT_BEACON_OTHER_BSSID; // Allow data retransmits
                sDhcpXid = 0x47425230u ^ ((u32)gLinkWifiMac[1] << 16) ^ gLinkWifiMac[2] ^ sOnlVBlank;
                setOnlineStage(ONL_DHCP_DISC);
            }
        }
        else if ((typeSubtype == 0x00C0u || typeSubtype == 0x00A0u) && sOnlStage > ONL_AUTH)
        {
            // Deauth / Disassoc from AP: reconnect
            W_RXFILTER = RXFILTER_MGMT_BEACON_OTHER_BSSID | RXFILTER_MGMT_NONBEACON_OTHER_BSSID | RXFILTER_MGMT_NONBEACON_OTHER_BSSID_EX;
            setOnlineStage(ONL_AUTH);
        }
        return;
    }

    // 2. Data frames FromDS=1 (supports both Data 0x0208 and QoS Data 0x0288)
    if ((fc & 0x037Cu) != 0x0208u)
        return;
    if (!(buf[5] == sApBssid[0] && buf[6] == sApBssid[1] && buf[7] == sApBssid[2]))
        return;
    int hdrLen = (fc & 0x0080u) ? 26 : 24;
    if (frameLen < hdrLen + 8)
        return;
    const u8* llc = ((const u8*)buf) + hdrLen;
    if (llc[0] != 0xAA || llc[1] != 0xAA || llc[2] != 0x03)
        return;
    const u16 ethType = rdBe16(llc + 6);
    const u8* pkt = llc + 8;
    const int pktLen = frameLen - hdrLen - 8;

    // ARP
    if (ethType == 0x0806u && pktLen >= 28)
    {
        const u16 oper = rdBe16(pkt + 6);
        u32 spa, tpa;
        memcpy(&spa, pkt + 14, 4);
        memcpy(&tpa, pkt + 24, 4);
        if (oper == 2 && sOnlStage == ONL_ARP && spa == sNextHopIp)
        {
            memcpy(sGwMac, pkt + 8, 6);
            setOnlineStage(ONL_HANDSHAKE);
        }
        else if (oper == 1 && sMyIp && tpa == sMyIp)
        {
            memcpy(sArpTargetMac, pkt + 8, 6);
            sArpTargetIp = spa;
            sArpReplyPending = true;
        }
        return;
    }

    // IPv4 + UDP
    if (ethType != 0x0800u || pktLen < 28)
        return;
    if ((pkt[0] >> 4) != 4 || pkt[9] != 17)
        return;
    int ihl = (pkt[0] & 0x0Fu) * 4;
    if (ihl < 20 || pktLen < ihl + 8)
        return;
    const u8* udp = pkt + ihl;
    const u16 dstPort = rdBe16(udp + 2);
    const int udpLen = rdBe16(udp + 4);
    if (udpLen < 8 || ihl + udpLen > pktLen)
        return;
    const u8* udata = udp + 8;
    const int ulen = udpLen - 8;

    // DHCP Offer / ACK
    if (dstPort == 68 && (sOnlStage == ONL_DHCP_DISC || sOnlStage == ONL_DHCP_REQ) && ulen >= 244)
    {
        u32 xid;
        memcpy(&xid, udata + 4, 4);
        if (udata[0] != 2 || xid != sDhcpXid) return;
        if (udata[236] != 99 || udata[237] != 130 || udata[238] != 83 || udata[239] != 99) return;
        u8 msgType = 0;
        u32 mask = 0x00FFFFFFu, gw = 0, srv = 0;
        int o = 240;
        while (o < ulen)
        {
            u8 opt = udata[o++];
            if (opt == 0) continue;
            if (opt == 255) break;
            if (o >= ulen) break;
            u8 olen = udata[o++];
            if (o + olen > ulen) break;
            if (opt == 53 && olen >= 1) msgType = udata[o];
            else if (opt == 1 && olen >= 4) memcpy(&mask, udata + o, 4);
            else if (opt == 3 && olen >= 4) memcpy(&gw, udata + o, 4);
            else if (opt == 54 && olen >= 4) memcpy(&srv, udata + o, 4);
            o += olen;
        }
        if (sOnlStage == ONL_DHCP_DISC && msgType == 2)
        {
            memcpy(&sMyIp, udata + 16, 4);
            sSubnetMask = mask;
            sGwIp = gw ? gw : srv;
            sDhcpSrvIp = srv;
            setOnlineStage(ONL_DHCP_REQ);
        }
        else if (sOnlStage == ONL_DHCP_REQ && msgType == 5)
        {
            memcpy(&sMyIp, udata + 16, 4);
            if (mask) sSubnetMask = mask;
            if (gw) sGwIp = gw;
            if (sOnlCfg.myIpOut) *sOnlCfg.myIpOut = sMyIp;
            sNextHopIp = ((sOnlCfg.serverIp & sSubnetMask) == (sMyIp & sSubnetMask))
                ? sOnlCfg.serverIp : sGwIp;
            setOnlineStage(ONL_ARP);
        }
        return;
    }

    // G3 Relay Packets
    if (dstPort == sLocalPort && ulen >= (int)G3_HDR_LEN)
    {
        if (udata[0] != 'G' || udata[1] != '3' || udata[2] != 1)
            return;
        const u8 mtype = udata[3];
        const u32 room = rdLe32(udata + 4);
        const u16 cid  = rdLe16(udata + 8);
        if (room != sOnlCfg.roomId)
            return;
        sOnlLastAlive = sOnlVBlank;
        if (mtype == G3_ECHO_ACK && sOnlStage == ONL_HANDSHAKE)
        {
            if (ulen > (int)G3_HDR_LEN && sOnlCfg.peersOut)
                *sOnlCfg.peersOut = udata[G3_HDR_LEN];
            setOnlineStage(ONL_READY);
            sOnlNextAction = sOnlVBlank + 120;
        }
        else if (mtype == G3_PONG)
        {
            if (ulen > (int)G3_HDR_LEN && sOnlCfg.peersOut)
                *sOnlCfg.peersOut = udata[G3_HDR_LEN];
        }
        else if (mtype == G3_DATA && sOnlStage == ONL_READY && cid != sClientId)
        {
            ++sOnlRxCount;
            if (sOnlCfg.rxCountOut) *sOnlCfg.rxCountOut = sOnlRxCount;
            if (sRxFunc && ulen > (int)G3_HDR_LEN)
                sRxFunc(sGwMac, udata + G3_HDR_LEN, (u32)(ulen - (int)G3_HDR_LEN));
        }
    }
}

static void drainRx(void)
{
    u32 end = W_RXBUF_END & 0x1FFE;
    u32 begin = W_RXBUF_BEGIN & 0x1FFE;
    int guard = 8;
    while (W_RXBUF_WRCSR != W_RXBUF_READCSR && guard--)
    {
        u32 base = W_RXBUF_READCSR << 1;
        u16 hdr[HDR_RX_SIZE / 2];
        readRx(base, hdr, HDR_RX_SIZE);
        int frameLength = hdr[4];
        u32 next = base + HDR_RX_SIZE + ((frameLength + 3) & ~3);
        if (next >= end)
            next -= end - begin;

        if (sOnlineMode)
        {
            if (frameLength >= 24 && frameLength <= (int)sizeof(sRxBuf))
            {
                u32 body = base + HDR_RX_SIZE;
                if (body >= end) body -= end - begin;
                readRx(body, sRxBuf, frameLength);
                handleOnlineFrame(sRxBuf, frameLength);
            }
            W_RXBUF_READCSR = next >> 1;
            continue;
        }

        RfuDiag* diag = rfuDiagBlock();
        const bool diagOn = diag->a7.magic == RFU_DIAG_MAGIC;
        if (diagOn)
            diag->a7.cntRxLink++;
        u32 rxReason = RFUD_RJ_NONE;
        u32 wireSeq = 0;
        u32 wireType = 0;
        if (frameLength < 24 || frameLength > (int)sizeof(sRxBuf))
            rxReason = RFUD_RJ_LINK_LEN;
        else
        {
            u32 body = base + HDR_RX_SIZE;
            if (body >= end)
                body -= end - begin;
            readRx(body, sRxBuf, frameLength);
            if (frameLength >= 24 + 12)
            {
                const u8* wire = (const u8*)&sRxBuf[12];
                memcpy(&wireSeq, wire + 4, sizeof(u32));
                memcpy(&wireType, wire + 8, sizeof(u32));
            }
            if ((sRxBuf[0] & 0xFC) != 0x08)
                rxReason = RFUD_RJ_LINK_NOTDATA;
            else if (!(sRxBuf[8] == sLinkBssid[0] && sRxBuf[9] == sLinkBssid[1] && sRxBuf[10] == sLinkBssid[2]))
                rxReason = RFUD_RJ_LINK_BSSID;
            else if (sRxBuf[5] == gLinkWifiMac[0] && sRxBuf[6] == gLinkWifiMac[1] && sRxBuf[7] == gLinkWifiMac[2])
                rxReason = RFUD_RJ_LINK_SELF;
            else if (sRxFunc)
                sRxFunc(&sRxBuf[5], (const u8*)&sRxBuf[12], frameLength - 24);
        }
        if (diagOn && rxReason != RFUD_RJ_NONE)
        {
            diag->a7.cntRxLinkDrop++;
            rfuDiagEvent(RFUD_RX_LINK, wireType & 0xFF, wireSeq,
                rxReason | ((u32)frameLength << 8), diag->a7.arm7Tick);
        }
        W_RXBUF_READCSR = next >> 1;
    }
}

void lwifi_onlineVBlank(void)
{
    if (!sOnlineMode)
        return;
    ++sOnlVBlank;
    if (sArpReplyPending && sendArpPacket(2, sArpTargetMac, sArpTargetMac, sArpTargetIp))
        sArpReplyPending = false;

    if ((s32)(sOnlVBlank - sOnlNextAction) < 0)
        return;

    switch (sOnlStage)
    {
    case ONL_SCAN:
        sScanCh = (u8)((sScanCh % 13u) + 1u);
        setChannel(sScanCh);
        sendProbeReq();
        sOnlNextAction = sOnlVBlank + 15; // ~250 ms per channel
        break;
    case ONL_AUTH:
        if (++sOnlRetries > 12)
        {
            W_RXFILTER = RXFILTER_MGMT_BEACON_OTHER_BSSID | RXFILTER_MGMT_NONBEACON_OTHER_BSSID | RXFILTER_MGMT_NONBEACON_OTHER_BSSID_EX;
            setOnlineStage(ONL_SCAN);
        }
        else
        {
            sendAuthReq();
            sOnlNextAction = sOnlVBlank + 15;
        }
        break;
    case ONL_ASSOC:
        if (++sOnlRetries > 12)
            setOnlineStage(ONL_AUTH);
        else
        {
            sendAssocReq();
            sOnlNextAction = sOnlVBlank + 15;
        }
        break;
    case ONL_DHCP_DISC:
        if (++sOnlRetries > 12)
            setOnlineStage(ONL_AUTH);
        else
        {
            sendDhcp(false);
            sOnlNextAction = sOnlVBlank + 45;
        }
        break;
    case ONL_DHCP_REQ:
        if (++sOnlRetries > 10)
            setOnlineStage(ONL_DHCP_DISC);
        else
        {
            sendDhcp(true);
            sOnlNextAction = sOnlVBlank + 45;
        }
        break;
    case ONL_ARP:
        if (++sOnlRetries > 12)
            setOnlineStage(ONL_DHCP_DISC);
        else
        {
            static const u16 zeroMac[3] = { 0, 0, 0 };
            sendArpPacket(1, sBcastMac, zeroMac, sNextHopIp);
            sOnlNextAction = sOnlVBlank + 30;
        }
        break;
    case ONL_HANDSHAKE:
        if (++sOnlRetries > 15)
            setOnlineStage(ONL_ARP);
        else
        {
            sendG3Packet(G3_ECHO_REQ, "HI", 2, 0x0A);
            sOnlNextAction = sOnlVBlank + 30;
        }
        break;
    case ONL_READY:
        if (sOnlVBlank - sOnlLastAlive > 1500) // 25 s silence: re-handshake
        {
            setOnlineStage(ONL_HANDSHAKE);
        }
        else if (sendG3Packet(G3_PING, NULL, 0, 0x0A))
        {
            sOnlNextAction = sOnlVBlank + 120; // ~2 s keepalive
        }
        else
        {
            sOnlNextAction = sOnlVBlank + 5; // TX busy, retry shortly
        }
        break;
    }
}

bool lwifi_onlineIsReady(void)
{
    return !sOnlineMode || sOnlStage == ONL_READY;
}

bool lwifi_sendOnlineEcho(const void* payload, u32 payloadLen)
{
    if (!sOnlineMode || sOnlStage != ONL_READY || !payload || !payloadLen || payloadLen > 64u)
        return false;
    if (W_TXBUSY & (1 << 3))
        return false;
    return sendG3Packet(G3_ECHO_REQ, payload, payloadLen, 0x0A);
}

void lwifi_poll(void)
{
    RfuDiag* diag = rfuDiagBlock();
    if (sTxPending && !(W_TXBUSY & (1 << 3)))
    {
        sTxPending = 0;
        if (diag->a7.magic == RFU_DIAG_MAGIC)
        {
            diag->a7.cntTxDone++;
            rfuDiagEvent(RFUD_TX_DONE, sTxType, sTxTag, W_TXSTAT & 0xFFFF, diag->a7.arm7Tick);
        }
    }
    drainRx();
}

void lwifi_setRxCallback(lwifi_rx_func_t func)
{
    sRxFunc = func;
}

bool lwifi_sendFrame(const u16* dstMac, const void* payload, u32 payloadLength, u32 seq, u32 msgType)
{
    RfuDiag* diag = rfuDiagBlock();
    if ((W_TXBUSY & (1 << 3)) || (payloadLength & 1) || payloadLength > 128)
    {
        if (diag->a7.magic == RFU_DIAG_MAGIC)
        {
            diag->a7.cntTxBusy++;
            rfuDiagEvent(RFUD_TX_BUSY, msgType, seq, W_TXSTAT & 0xFFFF, diag->a7.arm7Tick);
        }
        return false;
    }
    if (sOnlineMode)
    {
        if (sOnlStage != ONL_READY)
            return false;
        if (!sendG3Packet(G3_DATA, payload, payloadLength, 0x14))
            return false;
    }
    else
    {
        if (!sendRaw80211(0x0008, dstMac, gLinkWifiMac, sLinkBssid, (const u8*)payload, payloadLength, 0x14))
            return false;
    }
    sTxTag = seq;
    sTxType = msgType;
    sTxPending = 1;
    if (diag->a7.magic == RFU_DIAG_MAGIC)
        diag->a7.cntTxAccept++;
    return true;
}

#define REG_GPIO_WIFI (*(volatile u16*)0x04004C04)
#define GPIO_WIFI_NTR (1u << 8)

bool lwifi_selectNtrMode(void)
{
    const u16 previous = REG_GPIO_WIFI;
    if (previous & GPIO_WIFI_NTR)
        return true;
    REG_GPIO_WIFI = previous | GPIO_WIFI_NTR;
    swi_waitByLoop(5 * 134056);
    if (!(REG_GPIO_WIFI & GPIO_WIFI_NTR))
        return false;
    sPreviousWifiMode = previous;
    sRestoreWifiMode = true;
    return true;
}

void lwifi_restoreMode(void)
{
    if (!sRestoreWifiMode)
        return;
    REG_GPIO_WIFI = sPreviousWifiMode;
    sRestoreWifiMode = false;
}

enum LwifiInitCode lwifi_init(int channel, u32* rfPinsStatus, u32* powerClock)
{
    sOnlineMode = false;
    sInitError = LWIFI_OK;
    const bool previousPower = REG_POWCNT & POWCNT_WIFI_ENABLE;
    const u16 previousWait = REG_WIFIWAITCNT;
    sys_setWifiPower(true);
    REG_WIFIWAITCNT = WIFI_RAM_N_10_CYCLES | WIFI_RAM_S_6_CYCLES | WIFI_IO_N_6_CYCLES | WIFI_IO_S_4_CYCLES;

    flash_readBytes(0, sFlash, sizeof(sFlash));

    W_MODE_RST = 0xFFFF;
    W_IE = 0;
    W_MODE_RST = 0;
    W_US_COMPARECNT = 0;
    W_US_COUNTCNT = 0;
    W_TXSTATCNT = 0;
    W_X_00A = 0;
    W_TXBUF_BEACON = 0;
    W_TXREQ_RESET = 0xFFFF;
    W_TXBUF_RESET = 0xFFFF;

    for (int i = 0; i < W_MACMEM_SIZE; i += 2)
        W_MACMEM(i) = 0;

    for (int i = 0; i < 3; i++)
        gLinkWifiMac[i] = flashHWord(F_MAC_ADDRESS + i * 2);

    W_POWER_US = 0;
    swi_waitByLoop(67109);
    W_BB_POWER = 0;
    u32 r1 = bbRead(1);
    bbWrite(1, r1 & 0x7F);
    bbWrite(1, r1);
    swi_waitByLoop(335544);
    rfInit();

    macInit();
    W_BB_MODE = 0x0100;
    for (int i = 0; i < 0x69; i++)
        bbWrite(i, flashByte(F_BB_CFG + i));

    W_MACADDR[0] = gLinkWifiMac[0];
    W_MACADDR[1] = gLinkWifiMac[1];
    W_MACADDR[2] = gLinkWifiMac[2];
    W_TX_RETRYLIMIT = 7;
    W_MODE_WEP = (W_MODE_WEP & ~(MODE_WEP_SLEEP_MASK | MODE_WEP_KEYLEN_MASK)) | MODE_WEP_SLEEP_OFF | MODE_WEP_KEYLEN_64BIT;

    setChannel(channel);
    bbWrite(MM3218_CCA, 0x00);
    bbWrite(MM3218_ENERGY_DETECTION_THRESHOLD, 0x1F);

    W_WEP_CNT = WEP_CNT_DISABLE;
    W_POST_BEACON = 0xFFFF;
    W_US_COUNTCNT = 1;
    W_POWER_TX = 0;
    W_BSSID[0] = sLinkBssid[0];
    W_BSSID[1] = sLinkBssid[1];
    W_BSSID[2] = sLinkBssid[2];
    W_TXREQ_SET = 0x000D;

    W_RXCNT = RXCNT_ENABLE_RX;
    W_RXBUF_BEGIN = LINK_RXBUF_START;
    W_RXBUF_WR_ADDR = (LINK_RXBUF_START & 0x1FFF) >> 1;
    W_RXBUF_END = LINK_RXBUF_END;
    W_RXBUF_READCSR = (LINK_RXBUF_START & 0x3FFF) >> 1;
    W_RXBUF_GAP = 0;
    W_RXBUF_GAPDISP = 0;
    W_RXCNT = RXCNT_ENABLE_RX | RXCNT_EMPTY_RXBUF;
    W_RXCNT = RXCNT_ENABLE_RX;

    W_IF = 0xFFFF;
    W_IE = 0;
    W_RXSTAT_OVF_IE = 0x1FFF;
    W_RXSTAT_INC_IE = 0;
    W_RXFILTER = 0;
    W_RXFILTER2 = RXFILTER2_IGNORE_DS_DS | RXFILTER2_IGNORE_STA_DS | RXFILTER2_IGNORE_DS_STA;
    W_TXSTATCNT = 0;
    W_X_00A = 0;
    W_MODE_RST = 1;
    W_US_COUNTCNT = 1;
    W_US_COMPARECNT = 1;
    W_POWER_048 = 0;
    W_POWER_TX &= ~2;
    W_POWERSTATE |= 2;
    W_TXREQ_RESET = 0xFFFF;

    const u16 startedAt = W_US_COUNT0;
    u16 pins = W_RF_PINS;
    const unsigned polls = isDSiMode() ? 40 : 4;
    for (unsigned i = 0; !sInitError && !(pins & 0x80) && i < polls; ++i)
    {
        swi_waitByLoop(8389);
        pins = W_RF_PINS;
    }
    if (!sInitError && !(pins & 0x80))
        sInitError = LWIFI_RX_PINS_TIMEOUT;
    *rfPinsStatus = ((u32)pins << 16) | W_RF_STATUS;
    const u16 elapsed = W_US_COUNT0 - startedAt;
    *powerClock = ((u32)W_POWERSTATE << 16) | elapsed;

    if (sInitError)
    {
        W_MODE_RST = 0;
        REG_WIFIWAITCNT = previousWait;
        sys_setWifiPower(previousPower);
    }
    return sInitError;
}

enum LwifiInitCode lwifi_initOnline(const struct LwifiOnlineCfg* cfg, u32* rfPinsStatus, u32* powerClock)
{
    enum LwifiInitCode code = lwifi_init(1, rfPinsStatus, powerClock);
    if (code != LWIFI_OK)
        return code;
    sOnlCfg = *cfg;
    sOnlineMode = true;
    sOnlVBlank = 0;
    sOnlLastAlive = 0;
    sScanCh = 0;
    sMyIp = 0;
    sGwIp = 0;
    sSubnetMask = 0x00FFFFFFu;
    sDhcpSrvIp = 0;
    sNextHopIp = 0;
    sOnlRxCount = 0;
    sArpReplyPending = false;
    sClientId = (u16)((gLinkWifiMac[1] ^ gLinkWifiMac[2]) | 1u);
    sLocalPort = (u16)(37373u + (gLinkWifiMac[2] & 0x3FFu));

    // Allow AP beacons, probe responses, auth/assoc responses, and FromDS=1 data frames
    W_RXFILTER = RXFILTER_MGMT_BEACON_OTHER_BSSID |
                 RXFILTER_MGMT_NONBEACON_OTHER_BSSID |
                 RXFILTER_MGMT_NONBEACON_OTHER_BSSID_EX;
    W_RXFILTER2 = RXFILTER2_IGNORE_DS_DS | RXFILTER2_IGNORE_STA_DS;
    setOnlineStage(ONL_SCAN);
    return LWIFI_OK;
}
