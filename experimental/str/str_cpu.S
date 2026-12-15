/* ARMv5TE, uniprocessor. Enter in SVC with IRQ/FIQ masked.
 * The C side has verified the 0x20000000 VA-PA delta for the code, context
 * and transition L1. Nothing below uses a stack until SVC sp is restored.
 */
#include <machine/asm.h>

#define DELTA 0x20000000
#define CTX_BANKS 20

.text
.arm
ENTRY(str_cpu_enter)
    stmdb sp!, {r4-r12,lr}
    mov r4, r0
    ldr r0, =str_context
    mrc p15, 0, r1, c1, c0, 0
    mrc p15, 0, r2, c2, c0, 0
    mrc p15, 0, r3, c3, c0, 0
    stmia r0!, {r1-r3}
    mrc p15, 0, r1, c13, c0, 0
    mrc p15, 0, r2, c1, c0, 1
    stmia r0!, {r1,r2}
    mrs r1, spsr
    stmia r0!, {r1,sp}
    msr cpsr_c, #0xd1
    mrs r1, spsr
    stmia r0!, {r1,r8-r14}
    .irp mode,0xd2,0xd7,0xdb
    msr cpsr_c, #\mode
    mrs r1, spsr
    stmia r0!, {r1,sp,lr}
    .endr
    msr cpsr_c, #0xdf
    stmia r0!, {sp,lr}
    msr cpsr_c, #0xd3
    mov r1, #0
    str r1, [r0, #20]          /* context[31], cleared before cache clean */
    bl str_clean
    mov r0, #0
    mcr p15, 0, r0, c7, c10, 4
    cmp r4, #2
    beq .Lbanks
    ldr r2, =0xfd300004          /* ZAURUS_MEMCTL_VBASE + MDREFR */
    ldr r3, [r2]
    orr r3, r3, #(1 << 22)
    mov r1, #3
#ifdef STR_BOXER
    /* PXA255 erratum 31. Switch to 99.53 MHz before asserting
     * self-refresh, leave the original CCCR latched for the boot ROM.
     * Context words 26..30 are outside the banked-register save area. */
    mrc p14, 0, r5, c6, c0, 0
    and r5, r5, #1
    ldr r6, =str_context
    str r5, [r6, #104]
    add r6, r6, #104
    mcr p15, 0, r6, c7, c10, 1
    mcr p15, 0, r0, c7, c10, 4
    ldr r6, =0xfd100000
    ldr r7, [r6]
    ldr r8, =0x121
    mov r9, #2
    mcr p14, 0, r0, c6, c0, 0
    b .Lrate
    .ltorg
    .balign 32
.Lrate:
    str r8, [r6]
    mcr p14, 0, r9, c6, c0, 0
    str r7, [r6]
    mov r10, #64
.Lsettle:
    subs r10, r10, #1
    bne .Lsettle
#endif
    b .Lsleep
    .ltorg
    .balign 32
.Lsleep:
    str r3, [r2]
    nop
    mcr p14, 0, r1, c7, c0, 0
    nop
    nop
    nop
    b .Lrejected
    .balign 32
.Lrejected:
    /* A rejected request must not leave SDRAM in self-refresh. */
    bic r3, r3, #(1 << 22)
    str r3, [r2]
#ifdef STR_BOXER
    orr r5, r5, #2
    mcr p14, 0, r5, c6, c0, 0
#endif
    mov r0, #1
    ldmia sp!, {r4-r12,pc}

/* Physical entry called by Sharp ROM (or the spitz PWRMODE model).
 * An identity alias keeps instruction fetch valid across the MMU change.
 * Use uncached mappings until we have switched to the original page table. */
    .balign 32
ENTRY(str_cpu_resume)
    msr cpsr_c, #0xd3
    mov r0, #0
    mcr p15, 0, r0, c7, c7, 0
    mcr p15, 0, r0, c8, c7, 0
    ldr r4, =str_context - DELTA
    ldmia r4, {r5-r9}
    mcr p15, 0, r9, c1, c0, 1
    mcr p15, 0, r8, c13, c0, 0
    mov r1, #3
    mcr p15, 0, r1, c3, c0, 0
    ldr r2, =str_l1 - DELTA
    mcr p15, 0, r2, c2, c0, 0
    ldr r3, =.Lvirtual
    bic r1, r5, #0x1000
    bic r1, r1, #0x000c
    mcr p15, 0, r1, c1, c0, 0
    nop
    nop
    nop
    mov pc, r3
    .ltorg
    .balign 32
.Lvirtual:
    mcr p15, 0, r6, c2, c0, 0
    mcr p15, 0, r7, c3, c0, 0
    mcr p15, 0, r0, c8, c7, 0
    mcr p15, 0, r5, c1, c0, 0
    mrc p15, 0, r0, c2, c0, 0
    mov r0, r0
    sub pc, pc, #4
    ldr r0, =str_context
    mov r1, #1
#ifdef STR_BOXER
    ldr r2, [r0, #104]
    mcr p14, 0, r2, c6, c0, 0
#endif
    str r1, [r0, #124]         /* reached physical resume via PSPR */
.Lbanks:
    ldr r0, =str_context + CTX_BANKS
    ldmia r0!, {r1,sp}
    msr spsr_cxsf, r1
    msr cpsr_c, #0xd1
    ldmia r0!, {r1,r8-r14}
    msr spsr_cxsf, r1
    .irp mode,0xd2,0xd7,0xdb
    msr cpsr_c, #\mode
    ldmia r0!, {r1,sp,lr}
    msr spsr_cxsf, r1
    .endr
    msr cpsr_c, #0xdf
    ldmia r0!, {sp,lr}
    msr cpsr_c, #0xd3
    mov r0, #0
    ldmia sp!, {r4-r12,pc}
    .ltorg
