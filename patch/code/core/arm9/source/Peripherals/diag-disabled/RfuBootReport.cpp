#include "common.h"
#include "cp15.h"
#include "Rfu.h"

namespace {
#define CONST
#include "freeze_font.inc"
#undef CONST

void line(volatile u16* pixels, unsigned y, const char* text)
{
    unsigned col = 0;
    for (; *text && col < 29; ++text, ++col)
    {
        const char c = *text;
        const unsigned glyph = c >= '0' && c <= '9' ? c - '0' + 1 :
                               c >= 'A' && c <= 'Z' ? c - 'A' + 11 : 0;
        for (unsigned row = 0; row < 7; ++row)
            for (unsigned x = 0; x < 5; ++x)
                if (font[glyph][row] & (1 << (4 - x)))
                    pixels[(y + row) * 256 + 10 + col * 8 + x] = 0xffff;
    }
}

void hexPair(volatile u16* pixels, unsigned y, const char* label, u32 value)
{
    char text[29];
    unsigned pos = 0;
    for (; label[pos]; ++pos)
        text[pos] = label[pos];
    for (int shift = 28; shift >= 0; shift -= 4)
    {
        if (shift == 12) text[pos++] = ' ';
        text[pos++] = "0123456789ABCDEF"[(value >> shift) & 15];
    }
    text[pos] = 0;
    line(pixels, y, text);
}

void frame()
{
    auto& vcount = *reinterpret_cast<volatile u16*>(0x04000006);
    while (vcount >= 192) {}
    while (vcount < 192) {}
}
}

void rfu_bootReport(bool dsiMode, bool rfuEnabled, bool cartSave, unsigned installResult)
{
    RfuRadioReport radio{};
    if (installResult == 3)
        for (unsigned i = 0; i < 30; ++i)
        {
            radio = rfu_radioReport();
            if (radio.stage >= 2) break;
            frame();
        }

    // The main splash engine is already on the top screen.
    auto* pixels = reinterpret_cast<volatile u16*>(0x06840000);
    for (unsigned i = 0; i < 256 * 192; ++i) pixels[i] = 0x8000;
    line(pixels, 16, "GBR3 RFU02D BOOT CHECK");
    line(pixels, 42, dsiMode ? "MODE DSI" : "MODE DS");
    line(pixels, 56, rfuEnabled ? "RFU CONFIG ON" : "RFU CONFIG OFF");
    line(pixels, 70, cartSave ? "SAVE CART" : "SAVE SD");
    static const char* const checks[] = {"ROM NOT CHECKED", "ROM ID MISMATCH", "ROM STWI MISMATCH", "ROM BPRJ00 MATCH"};
    line(pixels, 84, checks[installResult]);
    static const char* const states[] = {"RADIO NO ARM7 RESPONSE", "RADIO START TIMEOUT", "RADIO READY", "RADIO INIT FAILED", "RADIO MODE SWITCH FAILED"};
    line(pixels, 98, installResult == 3 ? states[radio.stage <= 4 ? radio.stage : 0] : "RADIO SKIPPED");
    if (radio.stage == 2 || radio.stage == 3)
    {
        static const char* const details[] = {"CHECK OK", "BB BUSY BEFORE READ", "BB BUSY AFTER READ",
            "BB BUSY BEFORE WRITE", "BB BUSY AFTER WRITE", "RF BUSY BEFORE WRITE",
            "RF BUSY AFTER WRITE", "RX PINS TIMEOUT"};
        line(pixels, 112, details[radio.initCode <= 7 ? radio.initCode : 0]);
        hexPair(pixels, 126, "RF PINS STAT ", radio.rfPinsStatus);
        hexPair(pixels, 140, "POWER WAIT US ", radio.powerClock);
    }
    line(pixels, 166, "PRESS A TO START GAME");
    dc_flushRange(const_cast<u16*>(pixels), 256 * 192 * 2);
    dc_drainWriteBuffer();
    auto& display = *reinterpret_cast<volatile u32*>(0x04000000);
    auto& brightness = *reinterpret_cast<volatile u16*>(0x0400006c);
    auto& keys = *reinterpret_cast<volatile u16*>(0x04000130);
    const u32 oldDisplay = display;
    const u16 oldBrightness = brightness;
    brightness = 0;
    display = 0xA0000; // Direct display from LCDC bank C.
    while (!(keys & 1)) frame();
    while (keys & 1) frame();
    while (!(keys & 1)) frame();
    display = oldDisplay;
    brightness = oldBrightness;
}
