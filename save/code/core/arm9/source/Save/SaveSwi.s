.text
.altmacro

#include "AsmMacros.inc"

arm_func sav_swiHandler
    cmp r13, #0x90
        beq sav_swiReadSaveByte
    cmp r13, #0x91
        beq sav_swiWriteSaveByte
    cmp r13, #0x92
        beq sav_swiReadSaveByteFromFile
    cmp r13, #0x93
        beq sav_swiWriteSaveByteToFile
    cmp r13, #0x94
        beq sav_swiFlushSaveFile
    cmp r13, #0x9A
        beq sav_swiReadSaveBlockFromFile
    cmp r13, #0x9B
        beq sav_swiWriteSaveBlockToFile
    cmp r13, #0x9C
        beq sav_swiFillSaveBlockToFile
    cmp r13, #0x9D
        beq sav_swiWriteFlashByte1MToFile
    cmp r13, #0x9E
        beq sav_swiResetLastFlashSector
    cmp r13, #0x9F
        beq sav_swiReturnToSysMode
    adr r12, (sav_swiTable - (0x80 * 4))
    ldr r12, [r12, r13, lsl #2]
    msr cpsr_c, #0x9F
    push {r0-r3,r12,lr}
    mov r0, lr
#ifndef GBAR3_TEST
    bl jit_ensureBlockJitted
#endif
    pop {r0-r3,r12}
    // Only Slot-2 cartridge mode needs privileged system mode (IRQs masked).
    // In SD card mode, run Flash/EEPROM callbacks in user mode (IRQs enabled)
    // so GBA VBlank and audio DMA IRQs keep firing smoothly during SD I/O.
    push {r11}
    ldr r11,= g_useSlot2Save
    ldrb r11, [r11]
    cmp r11, #0
    beq 1f
    pop {r11}
    blx r12
    msr cpsr_c, #0x10
    pop {lr}
    bx lr
1:
    pop {r11}
    msr cpsr_c, #0x10
    blx r12
    pop {lr}
    bx lr

.global sav_swiTable
sav_swiTable:
    .space 16 * 4

arm_func sav_swiReadSaveByte
    ldr r1,= gSaveData
    ldrb r0, [r1, r0]
    movs pc, lr

arm_func sav_swiWriteSaveByte
    ldr r2,= gSaveData
    strb r1, [r2, r0]
    movs pc, lr

arm_func sav_swiReadSaveByteFromFile
    msr cpsr_c, #0x9F
    push {lr}
    adr lr, returnFromSwi
    b sav_readSaveByteFromFile

arm_func sav_swiWriteSaveByteToFile
    msr cpsr_c, #0x9F
    push {lr}
    adr lr, returnFromSwi
    b sav_writeSaveByteToFile

arm_func sav_swiFlushSaveFile
    msr cpsr_c, #0x9F
    push {lr}
    adr lr, returnFromSwi
    b sav_flushSaveFile

arm_func sav_swiReadSaveBlockFromFile
    msr cpsr_c, #0x9F
    push {lr}
    adr lr, returnFromSwi
    b sav_readSaveBlockFromFile

arm_func sav_swiWriteSaveBlockToFile
    msr cpsr_c, #0x9F
    push {lr}
    adr lr, returnFromSwi
    b sav_writeSaveBlockToFile

arm_func sav_swiFillSaveBlockToFile
    msr cpsr_c, #0x9F
    push {lr}
    adr lr, returnFromSwi
    b sav_fillSaveBlockToFile

arm_func sav_swiWriteFlashByte1MToFile
    msr cpsr_c, #0x9F
    push {lr}
    adr lr, returnFromSwi
    b sav_writeFlashByte1MToFile

arm_func sav_swiResetLastFlashSector
    msr cpsr_c, #0x9F
    push {lr}
    adr lr, returnFromSwi
    b sav_resetLastFlashSector

// Temporarily drops from System mode (0x9F, IRQs masked) to User mode (0x10,
// IRQs enabled) during Slot-2 Flash erase/program waits so GBA VBlank & audio
// IRQs execute normally, then traps back to System mode via Thumb SWI 0x9F.
arm_func slot2YieldToGbaIrqs
    push {r0-r3, r10, r11, r12, lr}
    bl emu_updateIrqs
    adr r0, (1f + 1)
    msr cpsr_c, #0x10
    bx r0
.thumb
1:
    nop
    nop
    swi 0x9F
.arm

arm_func sav_swiReturnToSysMode
    msr cpsr_c, #0x9F
    pop {r0-r3, r10, r11, r12, pc}

returnFromSwi:
    pop {lr}
    msr cpsr_c, #0x93
    movs pc, lr

thumb_func sav_callSwi0
    swi 0x80
thumb_func sav_callSwi1
    swi 0x81
thumb_func sav_callSwi2
    swi 0x82
thumb_func sav_callSwi3
    swi 0x83
thumb_func sav_callSwi4
    swi 0x84
thumb_func sav_callSwi5
    swi 0x85
thumb_func sav_callSwi6
    swi 0x86
thumb_func sav_callSwi7
    swi 0x87
thumb_func sav_callSwi8
    swi 0x88
thumb_func sav_callSwi9
    swi 0x89
thumb_func sav_callSwi10
    swi 0x8A
thumb_func sav_callSwi11
    swi 0x8B
thumb_func sav_callSwi12
    swi 0x8C
thumb_func sav_callSwi13
    swi 0x8D
thumb_func sav_callSwi14
    swi 0x8E
thumb_func sav_callSwi15
    swi 0x8F

thumb_func sav_readSaveByte
    swi 0x90
    bx lr

thumb_func sav_writeSaveByte
    swi 0x91
    bx lr

thumb_func sav_readSaveByteFromFileFromUserMode
    swi 0x92
    bx lr

thumb_func sav_writeSaveByteToFileFromUserMode
    swi 0x93
    bx lr

thumb_func sav_flushSaveFileFromUserMode
    swi 0x94
    bx lr

thumb_func sav_readSaveBlockFromFileFromUserMode
    swi 0x9A
    bx lr

thumb_func sav_writeSaveBlockToFileFromUserMode
    swi 0x9B
    bx lr

thumb_func sav_fillSaveBlockToFileFromUserMode
    swi 0x9C
    bx lr

thumb_func sav_writeFlashByte1MToFileFromUserMode
    swi 0x9D
    bx lr

thumb_func sav_resetLastFlashSectorFromUserMode
    swi 0x9E
    bx lr
