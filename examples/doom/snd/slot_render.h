/**
 * Copyright (C) 2001-2020 Mitsutaka Okazaki
 * Copyright (C) 2021-2022 Graham Sanderson
 */
 #ifndef _SLOT_RENDER_H_
#define _SLOT_RENDER_H_
#ifdef __cplusplus
extern "C" {
#endif
#include <stdint.h>
#define EG_BITS 9
#define EG_MUTE ((1 << EG_BITS) - 1)
#define EG_MAX (0x1f0) // 93dB

/* sine table */
#define PG_BITS 10 /* 2^10 = 1024 length sine table */
#define PG_WIDTH (1 << PG_BITS)

/* phase increment counter */
#define DP_BITS 20
#define DP_WIDTH (1 << DP_BITS)
#define DP_BASE_BITS (DP_BITS - PG_BITS)

/* pitch modulator */
#define PM_PG_BITS 3
#define PM_PG_WIDTH (1 << PM_PG_BITS)

// no benefit that I can see to this being 22 - it just makes PM_DPHASE unruly at 512
#if 0
#define PM_DP_BITS 22
#else
#define PM_DP_BITS 13
#endif
#define PM_DP_WIDTH (1 << PM_DP_BITS)
#define PM_DPHASE (PM_DP_WIDTH / (1024 * 8))

/* voice data */
typedef struct __OPL_PATCH {
#if !EMU8950_NO_TLL
    /* 0 */ uint8_t TL;
    /* 1 */ uint8_t KL;
#else
    /* 0 */ uint8_t TL4;
    /* 1 */ uint8_t KL_SHIFT;
#endif
    /* 2 */ uint8_t FB;
    /* 3 */ uint8_t EG;
    /* 4 */ uint8_t ML;
    /* 5 */ uint8_t AR;
    /* 6 */ uint8_t DR;
    /* 7 */ uint8_t SL;
    /* 8 */ uint8_t RR;
    /* 9 */ uint8_t KR;
    /* a */ uint8_t AM;
    /* b */ uint8_t PM;
    uint8_t WS;
} OPL_PATCH;

enum __OPL_EG_STATE
{
    ATTACK, DECAY, SUSTAIN, RELEASE, UNKNOWN
};

struct SLOT_RENDER {
#include "slot_render_fields.h"

};


#ifdef __cplusplus
}
#endif
#endif