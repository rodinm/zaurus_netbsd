/* SPDX-License-Identifier: GPL-2.0-only
 * Enter with MMU and caches off from the project's zbsdmod. */
.syntax unified
.arm
.globl _start
_start:
    mov r0,#0
    mrc p15,0,r3,c0,c0,0
    and r3,r3,#0xff00
    cmp r3,#0x4100
    ldreq r1,=713          /* QEMU Spitz */
    ldrne r1,=543          /* PXA255, Husky board */
    ldr r2,=0xa0000100
    mov r4,r2
    adr r5,tags
    mov r6,#11
1:  ldr r7,[r5],#4
    str r7,[r4],#4
    subs r6,r6,#1
    bne 1b
    mcr p15,0,r0,c7,c10,4
    b linux
.ltorg
tags:
    .word 5,0x54410001,1,4096,0
    .word 4,0x54410002,0x04000000,0xa0000000
    .word 0,0
.balign 4096
linux:
.incbin "linux-6.1.128/arch/arm/boot/zImage"
