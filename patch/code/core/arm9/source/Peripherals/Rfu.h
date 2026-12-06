#pragma once

unsigned rfu_install(u32 gameCode, u8 revision, bool startActive = true);
struct RfuRadioReport {
    u32 stage, initCode, rfPinsStatus, powerClock;
};
RfuRadioReport rfu_radioReport();
void rfu_bootReport(bool dsiMode, bool rfuEnabled, bool cartSave, unsigned installResult);

void rfu_setOnlineConfig(const char* ssid, u16 ssidLen, u32 serverIp, u16 serverPort, u32 roomId, bool startOnline = true);
