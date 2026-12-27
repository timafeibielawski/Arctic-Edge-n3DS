@ memcpy for the ARM11: prefetch and eight words at a time. newlib's copies single words
@ without prefetching, and single bytes when the pointers are not word aligned.
    .syntax unified
    .arch armv6k
    .arm
    .section .text.memcpy,"ax",%progbits
    .global memcpy
    .type memcpy,%function
    .align 5
memcpy:
    cmp r2, #16
    blo .Ltail_small
    push {r0, r4-r10, lr}
.Lalign:
    tst r0, #3
    beq .Laligned
    ldrb r3, [r1], #1
    strb r3, [r0], #1
    sub r2, r2, #1
    b .Lalign
.Laligned:
    pld [r1]
    tst r1, #3
    bne .Lunaligned
    subs r2, r2, #32
    blo 2f
1:  pld [r1, #96]
    ldmia r1!, {r3-r10}
    subs r2, r2, #32
    stmia r0!, {r3-r10}
    bhs 1b
2:  tst r2, #16
    ldmiane r1!, {r3-r6}
    stmiane r0!, {r3-r6}
    b .Lwords
.Lunaligned:                    @ ARMv6 reads unaligned words from normal memory
    subs r2, r2, #16
    blo .Lwords                 @ aligning may have left fewer than 16
1:  pld [r1, #96]
    ldr r3, [r1], #4
    ldr r4, [r1], #4
    ldr r5, [r1], #4
    ldr r6, [r1], #4
    subs r2, r2, #16
    stmia r0!, {r3-r6}
    bhs 1b
.Lwords:
    tst r2, #8
    ldrne r3, [r1], #4
    strne r3, [r0], #4
    ldrne r3, [r1], #4
    strne r3, [r0], #4
    tst r2, #4
    ldrne r3, [r1], #4
    strne r3, [r0], #4
    ands r2, r2, #3
    beq 4f
3:  ldrb r3, [r1], #1
    subs r2, r2, #1
    strb r3, [r0], #1
    bne 3b
4:  pop {r0, r4-r10, pc}
.Ltail_small:
    mov ip, r0
    cmp r2, #0
    bxeq lr
    orr r3, r0, r1
    tst r3, #3
    bne 6f
5:  subs r2, r2, #4
    ldrhs r3, [r1], #4
    strhs r3, [ip], #4
    bhi 5b
    bxeq lr
    adds r2, r2, #4
    bxeq lr
6:  ldrb r3, [r1], #1
    subs r2, r2, #1
    strb r3, [ip], #1
    bne 6b
    bx lr
    .size memcpy, .-memcpy
