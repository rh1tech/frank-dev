/* setjmp/longjmp for the program (frank-dev's C library has none): the
 * callee-saved registers of the AAPCS with the FPU, r4-r11, sp, lr, d8-d15 */
    .syntax unified
    .thumb
    .text
    .global setjmp
    .thumb_func
setjmp:
    mov     ip, sp
    stmia   r0!, {r4-r11, ip, lr}
    vstmia  r0!, {d8-d15}
    movs    r0, #0
    bx      lr

    .global longjmp
    .thumb_func
longjmp:
    ldmia   r0!, {r4-r11, ip, lr}
    vldmia  r0!, {d8-d15}
    mov     sp, ip
    movs    r0, r1
    it      eq
    moveq   r0, #1
    bx      lr
