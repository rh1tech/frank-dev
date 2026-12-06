/* frank-dev: <setjmp.h>. The firmware saves r4-r11, sp, lr and the FPU's
 * d8-d15: the registers a call keeps (AAPCS), so it works from TinyCC's code,
 * gcc's on a PC and gcc 2.95's on the board alike. */
#ifndef _SETJMP_H
#define _SETJMP_H
typedef int jmp_buf[26];
int setjmp(jmp_buf env);
void longjmp(jmp_buf env, int val);
#endif
