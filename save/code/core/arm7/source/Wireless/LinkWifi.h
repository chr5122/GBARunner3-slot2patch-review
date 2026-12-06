#pragma once
// Minimal NDS (NTR-mode) wifi bring-up, raw 802.11 frame TX/RX, and optional
// minimal NTR AP + DHCP/ARP + UDP relay mode for the GBA RFU/Cable adapter.
// Hardware init sequences adapted from BlocksDS DSWifi (MIT license).

#ifdef __cplusplus
extern "C" {
#endif

enum LwifiInitCode {
    LWIFI_OK, LWIFI_BB_READ_BEFORE, LWIFI_BB_READ_AFTER,
    LWIFI_BB_WRITE_BEFORE, LWIFI_BB_WRITE_AFTER, LWIFI_RF_WRITE_BEFORE,
    LWIFI_RF_WRITE_AFTER, LWIFI_RX_PINS_TIMEOUT
};

struct LwifiOnlineCfg {
    u32 serverIp;   // network byte order
    u32 roomId;
    u16 serverPort; // host byte order
    u16 ssidLen;
    char ssid[32];
    volatile u32* stageOut;
    volatile u32* myIpOut;
    volatile u32* peersOut;
    volatile u32* rxCountOut;
};

enum LwifiInitCode lwifi_init(int channel, u32* rfPinsStatus, u32* powerClock);
enum LwifiInitCode lwifi_initOnline(const struct LwifiOnlineCfg* cfg, u32* rfPinsStatus, u32* powerClock);

/// Select only the DS-compatible Wi-Fi controller when booted in DSi mode.
bool lwifi_selectNtrMode(void);
void lwifi_restoreMode(void);

/// @brief Own MAC address (3 halfwords), valid after lwifi_init.
extern u16 gLinkWifiMac[3];

/// @brief Sends a raw data frame (or UDP relay packet in online mode).
/// payload must be halfword aligned. Returns false when the TX slot is busy.
bool lwifi_sendFrame(const u16* dstMac, const void* payload, u32 payloadLength, u32 seq, u32 msgType);

/// @brief Callback for received data frames (from the ARM7 polling thread).
typedef void (*lwifi_rx_func_t)(const u16* srcMac, const u8* payload, u32 payloadLength);

void lwifi_setRxCallback(lwifi_rx_func_t func);

void lwifi_poll(void);
void lwifi_onlineVBlank(void);
bool lwifi_onlineIsReady(void);
bool lwifi_sendOnlineEcho(const void* payload, u32 payloadLen);

#ifdef __cplusplus
}
#endif
