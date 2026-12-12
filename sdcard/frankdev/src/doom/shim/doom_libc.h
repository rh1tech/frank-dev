/* included before every file: what frank-dev's C library lacks, as doomgeneric uses it */
#pragma once

/* newer Chocolate Doom's packed-struct macro (snd/i_oplmusic.c) */
#define PACKED_STRUCT(...) struct __VA_ARGS__ __attribute__((packed))
