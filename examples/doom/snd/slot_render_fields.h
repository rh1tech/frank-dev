/* frank-dev: struct SLOT_RENDER's members, in their own file so that OPL_SLOT
 * (emu8950.h) can have them in itself without an unnamed struct member (a
 * Microsoft extension gcc 2.95 lacks). No include guard: included twice. */
// stutff the assembly cares about is duplicate at the top so we can be sure of its order witout #ifs
#if EMU8950_ASM
    // note there is code that writes zero to all for at once
    /* 0x00 */ uint8_t eg_state;         /* current state */
    /* 0x01 */ uint8_t eg_rate_h;        /* eg speed rate high 4bits */
    /* 0x02 */ uint8_t eg_rate_l;        /* eg speed rate low 2bits */
    /* 0x03 */ uint8_t eg_shift;         /* shift for eg global counter, controls envelope speed */

    /* 0x04 */ uint8_t nine_minus_FB;
    /* 0x05 */ uint8_t rks;              /* key scale offset (rks) for eg speed */
    uint16_t pad2;
    /* 0x08 */ int16_t eg_out;           /* eg output */
    /* 0x0a */ uint16_t tll;             /* total level + key scale level*/
    /* 0x0c */ int32_t eg_out_tll_lsl3;  /* (eg_out + tll) << 3 */
    // only used for mod slot
    /* 0x10 */ int32_t output[2];        /* output value, latest and previous. */
    // these are actually opl local not slot local
    /* 0x18 */ int16_t *mod_buffer;
    /* 0x1c */ int32_t *buffer;
    /* 0x20 */ uintptr_t buffer_mod_buffer_offset;
    /* 0x24 */ OPL_PATCH *patch;
#else
    uint8_t eg_state;         /* current state */
    uint8_t eg_rate_h;        /* eg speed rate high 4bits */
    uint8_t eg_rate_l;        /* eg speed rate low 2bits */
#if EMU8950_SLOT_RENDER
    uint8_t nine_minus_FB;
    int32_t eg_out_tll_lsl3;  /* (eg_out + tll) << 3 */
#endif
    uint8_t rks;              /* key scale offset (rks) for eg speed */
    int16_t eg_out;           /* eg output */
    uint16_t tll;             /* total level + key scale level*/
    // only used for mod slot
    int32_t output[2];        /* output value, latest and previous. */
    // these are actually opl local not slot local
    int16_t *mod_buffer;
    int32_t *buffer;
    uint32_t eg_shift;        /* shift for eg global counter, controls envelope speed */
    OPL_PATCH *patch;
#endif
    uint16_t fnum;            /* f-number (9 bits) */
    uint16_t efix_pg_phase_multiplier; /* ml_table[slot->patch->ML]) << slot->blk >> 1 */
    uint8_t blk;              /* block (3 bits) */
    uint32_t pg_phase;        /* pg phase */ // note this moves twice as fast in slot_render version
#if EMU8950_SLOT_RENDER
//#if !PICO_ON_DEVICE
    uint32_t efix_pg_pm_x_fnum3ff; /* efix_pg_phase_multiplier * (fnum & 0x3ff) */
//#endif
#endif

#if EMU8950_SLOT_RENDER
    uint8_t *lfo_am_buffer_lsl3;
#else
    uint8_t *lfo_am_buffer;
#endif
    uint8_t pm_mode;

#if !EMU8950_NO_WAVE_TABLE_MAP
    uint16_t *wave_table;     /* wave table */
#else
#if EMU8950_SLOT_RENDER
#if !PICO_ON_DEVICE
    uint16_t *logsin_table;
    int8_t *efix_pm_table;
#endif
#endif
#if !PICO_ON_DEVICE
    uint16_t *wav_or_table;
#endif
#endif
