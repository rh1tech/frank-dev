#pragma once
/* r4-r11, sp, lr, then d8-d15 (port/setjmp.S) */
typedef int jmp_buf[26];
int setjmp(jmp_buf env);
void longjmp(jmp_buf env, int val) __attribute__((noreturn));
