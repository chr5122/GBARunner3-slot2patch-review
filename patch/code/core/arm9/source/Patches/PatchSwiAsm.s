.section ".itcm", "ax"
.altmacro

#include "AsmMacros.inc"

arm_func patch_swiHandler
    // 0x95..0x99 are the RFU adapter's private SWIs. They must reach rfu_swi
    // with the guest's register set untouched: the stub saves r0-r12/lr on
    // its own stack and returns with movs pc, lr. Falling through to
    // sav_swiHandler would index sav_swiTable (16 entries, 0x80..0x8F) out of
    // range and blx a garbage pointer.
    cmp r13, #0x95
        blo 1f
    cmp r13, #0x99
        bls rfu_swi
1:
    cmp r13, #0xA0
        blo sav_swiHandler
    sub r13, r13, #(0xA0 + 1)
    ldr pc, [pc, r13, lsl #2]

.global patch_swiTable
patch_swiTable:
    .space 32 * 4

.end