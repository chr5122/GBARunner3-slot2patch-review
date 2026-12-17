#include <nds.h>
#include <libtwl/rtos/rtosIrq.h>
#include <libtwl/mem/memVram.h>
#include <libtwl/mem/memExtern.h>
#include <libtwl/ipc/ipcFifo.h>
#include <libtwl/ipc/ipcSync.h>
#include <libtwl/ipc/ipcFifoSystem.h>
#include "gbarunner9_patch_bin.h"
#include "gbarunner9_save_bin.h"
#include "three.h"
#include "threeGlow.h"
#include "splashBg.h"
#include "runner.h"
#include "../../../core/common/IpcChannels.h"
#include "../../../core/common/FsIpcCommand.h"

#define HANDSHAKE_PART0     0xA
#define HANDSHAKE_PART1     0xB
#define HANDSHAKE_PART2     0xC

typedef void (*gbarunner9_func_t)(int argc, char* argv[]);

static fs_ipc_cmd_t sDldiIpcCommand;

extern u8 _dldi_start[16 * 1024];

static void initIpc()
{
    // We cannot use ipc_initFifoSystem here, because it tries to initialize the
    // arm9 retrieve part as well, and assumes the rtos irq system is used.

    ipc_clearSendFifo();
    ipc_ackFifoError();
    ipc_disableRecvFifoNotEmptyIrq();
    ipc_disableSendFifoEmptyIrq();
    ipc_enableFifo();

    while (ipc_getArm7SyncBits() != HANDSHAKE_PART0);
    ipc_setArm9SyncBits(HANDSHAKE_PART0);
    while (ipc_getArm7SyncBits() != HANDSHAKE_PART1);
    ipc_setArm9SyncBits(HANDSHAKE_PART1);
    while (ipc_getArm7SyncBits() != HANDSHAKE_PART2);
    ipc_setArm9SyncBits(HANDSHAKE_PART2);

    // wait for the arm7 to finish its initialization
    while (ipc_getArm7SyncBits() != 7);
}

static bool tryInitDldi()
{
    *(vu16*)0x04000204 |= 0x800; // DS cartridge slot to arm7
    DC_FlushRange(_dldi_start, sizeof(_dldi_start));
    sDldiIpcCommand.cmd = FS_IPC_CMD_DLDI_SETUP;
    sDldiIpcCommand.buffer = _dldi_start;
    DC_FlushRange(&sDldiIpcCommand, sizeof(sDldiIpcCommand));
    ipc_sendWordDirect(((((u32)&sDldiIpcCommand) >> 2) << IPC_FIFO_MSG_CHANNEL_BITS) | IPC_CHANNEL_FS);
    while (ipc_isRecvFifoEmpty());
    return ipc_recvWordDirect();
}

static void loadSplashScreen()
{
    mem_setVramEMapping(MEM_VRAM_E_MAIN_BG_00000);
    mem_setVramFMapping(MEM_VRAM_FG_MAIN_OBJ_00000);
    mem_setVramGMapping(MEM_VRAM_FG_MAIN_OBJ_04000);

    dmaCopy(splashBgTiles, (void*)0x06000000, splashBgTilesLen);
    dmaCopy(splashBgMap, (void*)0x06001000, splashBgMapLen);
    dmaCopy(splashBgPal, (void*)0x05000000, splashBgPalLen);
    dmaCopy(threeGlowTiles, (void*)0x06004000, threeGlowTilesLen);
    dmaCopy(threeGlowMap, (void*)0x06001800, threeGlowMapLen);
    dmaCopy(threeGlowPal, (void*)0x05000020, threeGlowPalLen);
    dmaCopy(threeTiles, (void*)0x06400000, threeTilesLen);
    dmaCopy(runnerTiles, (void*)(0x06400000 + threeTilesLen), runnerTilesLen);
    dmaCopy(threePal, (void*)0x05000200, threePalLen);
    dmaCopy(runnerPal, (void*)0x05000220, runnerPalLen);
}

static bool hasSlot2GbaCart()
{
    // DSi / 3DS have no physical Slot-2 GBA cartridge slot.
    if (isDSiMode())
        return false;

    u16 savedExmemcnt = REG_EXMEMCNT;
    mem_setGbaCartridgeRamWait(EXMEMCNT_SLOT2_RAM_WAIT_10);
    mem_setGbaCartridgeRomWaits(EXMEMCNT_SLOT2_ROM_WAIT1_10, EXMEMCNT_SLOT2_ROM_WAIT2_6);
    mem_setGbaCartridgePhi(EXMEMCNT_SLOT2_PHI_LOW);
    mem_setGbaCartridgeCpu(EXMEMCNT_SLOT2_CPU_ARM9);

    // Use 32-bit reads (GBA bus is 16-bit). 0xAC..0xAF = gameCode, 0xB2 = fixed 0x96.
    u32 wordAC = *(const volatile u32*)0x080000ACu;
    u32 wordB0 = *(const volatile u32*)0x080000B0u;
    REG_EXMEMCNT = savedExmemcnt;

    if (wordAC == 0xFFFFFFFFu || wordAC == 0x00000000u)
        return false;
    u8 fixed96 = (u8)((wordB0 >> 16) & 0xFFu);
    return fixed96 == 0x96u;
}

int main(int argc, char* argv[])
{
    REG_IME = 0;
    rtos_disableIrqMask(~0u);
    rtos_ackIrqMask(~0u);

    initIpc();
    tryInitDldi();

    mem_setVramAMapping(MEM_VRAM_AB_LCDC);
    mem_setVramBMapping(MEM_VRAM_AB_LCDC);
    mem_setVramHMapping(MEM_VRAM_H_LCDC);
    mem_setVramIMapping(MEM_VRAM_I_LCDC);

    loadSplashScreen();

    // Dual-core routing:
    //   Launched with a .gba argument (argc > 1, e.g. TWiLight Menu++) -> Save core
    //   Launched directly (.nds, argc <= 1) -> Patch core if valid GBA cart in Slot-2,
    //                                          otherwise Save core (/rom.gba).
    bool usePatchCore;
    if (argc > 1 && argv && argv[1] && argv[1][0] != '\0')
    {
        usePatchCore = false;
    }
    else
    {
        usePatchCore = hasSlot2GbaCart();
    }

    const uint8_t* coreBin  = usePatchCore ? gbarunner9_patch_bin      : gbarunner9_save_bin;
    const size_t   coreSize = usePatchCore ? gbarunner9_patch_bin_size : gbarunner9_save_bin_size;

    // Relocate argv into 0x02000000..0x020007FF (unused .secure area inside GBA
    // EWRAM, strictly below gbarunner9's 0x02040000 .ewram/.ewram.bss). Because
    // the unified bootstrap embeds both cores, its .bss ends past 0x02040000,
    // so libnds's heap-allocated argv would otherwise be wiped by gbarunner9's
    // crt0 before gbaRunnerMain reads argv[1].
    int safeArgc = 0;
    char** safeArgv = nullptr;
    if (argc > 0 && argv)
    {
        constexpr int MAX_SAFE_ARGS = 4;
        char** dstArgv = reinterpret_cast<char**>(0x02000000);
        char* dstStr = reinterpret_cast<char*>(0x02000000 + MAX_SAFE_ARGS * sizeof(char*));
        char* dstEnd = reinterpret_cast<char*>(0x02000800);
        int count = argc < MAX_SAFE_ARGS ? argc : MAX_SAFE_ARGS;
        for (int i = 0; i < count; ++i)
        {
            if (!argv[i] || dstStr >= dstEnd)
            {
                dstArgv[i] = nullptr;
                continue;
            }
            dstArgv[i] = dstStr;
            const char* src = argv[i];
            while (*src && dstStr < dstEnd - 1)
                *dstStr++ = *src++;
            *dstStr++ = '\0';
        }
        safeArgc = count;
        safeArgv = dstArgv;
    }

    DC_FlushAll();
    DC_InvalidateAll();
    IC_InvalidateAll();
    dmaCopyHalfWords(3, coreBin, (void*)0x06800000, coreSize);

    ((gbarunner9_func_t)0x06800000)(safeArgc, safeArgv);

    return 0;
}
