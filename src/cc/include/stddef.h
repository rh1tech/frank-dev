/* frank-dev: <stddef.h> for programs compiled on the board. */
#ifndef _STDDEF_H
#define _STDDEF_H
typedef __SIZE_TYPE__ size_t;
typedef __PTRDIFF_TYPE__ ptrdiff_t;
typedef __WCHAR_TYPE__ wchar_t;
typedef int ssize_t;
#ifndef NULL
#define NULL ((void *)0)
#endif
#define offsetof(type, field) ((size_t) & ((type *)0)->field)
typedef union { long long ll; double d; } max_align_t;
#endif
