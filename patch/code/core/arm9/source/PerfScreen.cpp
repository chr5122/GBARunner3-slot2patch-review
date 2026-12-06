// Minimal boot write-gate & stubbed diagnostics (unused freeze/draw panels removed).
#include "PerfScreen.h"
#ifndef PERF_HOST_TEST
#include "X1Readonly.h"
#include "common.h"
#include "Fat/FsIpc.h"
#define CODE __attribute__((section(".ewram")))
#define STATE __attribute__((section(".ewram.bss")))
#define CONFIG __attribute__((used, section(".perf.data")))
#else
#define CODE
#define STATE
#define CONFIG
#endif

struct PerfConfig { uint32_t magic[3]; volatile uint32_t enabled; uint32_t end; };
extern "C" {
CONFIG PerfConfig gPerfConfig = {{0x33524650, 0x30313230, 0x32445253}, 0, 0x21444e45};
}

static STATE uint32_t sBootAudit[4];

extern "C" CODE void perfScreenInit(void) {}
extern "C" CODE void perfScreenVblankHook(void) {}
extern "C" CODE void perfScreenLoad(uint32_t, uint32_t, uint32_t) {}
extern "C" CODE void perfScreenSlowHit(void) {}
extern "C" CODE void perfScreenVictim(uint32_t, uint32_t) {}
extern "C" CODE void perfScreenWaitBegin(void) {}
extern "C" CODE void perfScreenWait(uint32_t) {}
extern "C" CODE void perfScreenRequest(uint32_t, uint32_t, uint32_t) {}
extern "C" CODE void perfScreenLog(void) {}
extern "C" CODE void perfScreenSync(void) {}
extern "C" CODE uint32_t perfScreenEnterScope(uint32_t) { return 0; }
extern "C" CODE void perfScreenLeaveScope(uint32_t) {}

// Persistent boot audit words: reads, rejected writes, stop/gate state, validated pre.
extern "C" void x1CountRead(void) { ++sBootAudit[0]; }
extern "C" void x1PreVerified(void) { sBootAudit[3] = 1; }
extern "C" bool x1HeartbeatEnabled(void) { return false; }

#ifndef PERF_HOST_TEST
extern "C" __attribute__((noreturn)) void x1Stop(uint32_t code)
{
    sBootAudit[2] = code;
    *(volatile uint32_t*)0x04000208 = 0; // ARM9 IME off
    for (;;) asm volatile("nop");
}
extern "C" __attribute__((noreturn)) void x1BlockedWrite(void)
{
    ++sBootAudit[1];
    x1Stop(X1_WRITE_ATTEMPT);
}
#endif

// Four-state one-way boot write gate:
// 0(initial, closed) -> OPEN -> CLOSED -> SEALED; warm boot goes 0 -> SEALED.
extern "C" bool d2BootWritesAllowed(void) { return sBootAudit[2] == 0xD2B001u; }
extern "C" CODE void d2BeginBootWrites(void)
{
    if (sBootAudit[2] != 0) x1Stop(48);
    sBootAudit[2] = 0xD2B001u;
}
extern "C" void d2EndBootWrites(void)
{
    if (!d2BootWritesAllowed()) x1Stop(48);
#ifndef PERF_HOST_TEST
    fs_waitForCompletionOfCurrentTransaction(false);
#endif
    sBootAudit[2] = 0xD2B002u;
}
extern "C" void d2SealRuntime(void)
{
    if (sBootAudit[2] != 0 && sBootAudit[2] != 0xD2B002u) x1Stop(48);
#ifndef PERF_HOST_TEST
    fs_waitForCompletionOfCurrentTransaction(false);
#endif
    sBootAudit[2] = 0xD2B003u;
}
