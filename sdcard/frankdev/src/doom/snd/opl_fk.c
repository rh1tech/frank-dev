//
// Copyright(C) 2005-2014 Simon Howard
// Copyright(C) 2021-2022 Graham Sanderson
// Copyright(C) 2026 Mikhail Matveev
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// DESCRIPTION:
//     The OPL driver for frank-dev: opl_sdl.c without SDL. The emu8950
//     emulator runs at the chip's own rate (OPL_FK_RATE); the sound module
//     (i_fksound.c) pulls the music with OPL_FK_Mix() as it fills the board's
//     sound buffer, and the callback queue (the MIDI player's timing) runs
//     there, in the game's thread: no locks are needed.
//

#include <stdio.h>
#include <string.h>

#include "doomtype.h"
#include "emu8950.h"
#include "opl.h"
#include "opl_internal.h"
#include "opl_queue.h"
#include "opl_fk.h"

typedef struct
{
    unsigned int rate;        // Number of times the timer is advanced per sec.
    unsigned int enabled;     // Non-zero if timer is enabled.
    unsigned int value;       // Last value that was set.
    uint64_t expire_time;     // Calculated time that timer will expire.
} opl_timer_t;

static opl_callback_queue_t *callback_queue;
static uint64_t current_time;     // us since the start
static int opl_fk_paused;
static uint64_t pause_offset;     // us spent paused
static OPL *emu8950_opl;
static int register_num = 0;

static opl_timer_t timer1 = { 12500, 0, 0, 0 };
static opl_timer_t timer2 = { 3125, 0, 0, 0 };

// Advance time by nsamples, invoking any callbacks due by then.

static void AdvanceTime(unsigned int nsamples)
{
    opl_callback_t callback;
    void *callback_data;
    uint64_t us;

    us = ((uint64_t) nsamples * OPL_SECOND) / OPL_FK_RATE;
    current_time += us;

    if (opl_fk_paused)
    {
        pause_offset += us;
    }

    while (!OPL_Queue_IsEmpty(callback_queue)
        && current_time >= OPL_Queue_Peek(callback_queue) + pause_offset)
    {
        if (!OPL_Queue_Pop(callback_queue, &callback, &callback_data))
        {
            break;
        }

        callback(callback_data);
    }
}

void OPL_FK_Mix(int32_t *acc, unsigned int n)
{
    unsigned int filled = 0;

    if (emu8950_opl == NULL)
    {
        return;
    }

    while (filled < n)
    {
        uint64_t nsamples;
        unsigned int i;

        // Samples until the next callback is due: render that many.

        if (opl_fk_paused || OPL_Queue_IsEmpty(callback_queue))
        {
            nsamples = n - filled;
        }
        else
        {
            uint64_t next = OPL_Queue_Peek(callback_queue) + pause_offset;

            nsamples = next > current_time ? next - current_time : 0;
            nsamples = (nsamples * OPL_FK_RATE + OPL_SECOND - 1) / OPL_SECOND;

            if (nsamples > n - filled)
            {
                nsamples = n - filled;
            }
        }

        // (OPL_calc() renders nothing without the rate converter)
        for (i = 0; i < nsamples; )
        {
            int16_t part[64];
            unsigned int j, k = nsamples - i < 64 ? nsamples - i : 64;

            OPL_calc_buffer(emu8950_opl, part, k);
            for (j = 0; j < k; j++)
            {
                acc[filled + i + j] += part[j];
            }
            i += k;
        }

        filled += nsamples;
        AdvanceTime(nsamples);
    }
}

static void OPL_FK_Shutdown(void)
{
    if (callback_queue != NULL)
    {
        OPL_Queue_Destroy(callback_queue);
        callback_queue = NULL;
    }

    if (emu8950_opl != NULL)
    {
        OPL_delete(emu8950_opl);
        emu8950_opl = NULL;
    }
}

static int OPL_FK_Init(unsigned int port_base)
{
    opl_fk_paused = 0;
    pause_offset = 0;
    callback_queue = OPL_Queue_Create();
    current_time = 0;
    emu8950_opl = OPL_new(OPL_FK_RATE * 72, OPL_FK_RATE);

    return emu8950_opl != NULL;
}

static unsigned int OPL_FK_PortRead(opl_port_t port)
{
    unsigned int result = 0;

    if (port == OPL_REGISTER_PORT_OPL3)
    {
        return 0xff;
    }

    if (timer1.enabled && current_time > timer1.expire_time)
    {
        result |= 0x80;   // Either have expired
        result |= 0x40;   // Timer 1 has expired
    }

    if (timer2.enabled && current_time > timer2.expire_time)
    {
        result |= 0x80;   // Either have expired
        result |= 0x20;   // Timer 2 has expired
    }

    return result;
}

static void OPLTimer_CalculateEndTime(opl_timer_t *timer)
{
    if (timer->enabled)
    {
        int tics = 0x100 - timer->value;
        timer->expire_time = current_time
                           + ((uint64_t) tics * OPL_SECOND) / timer->rate;
    }
}

static void WriteRegister(unsigned int reg_num, unsigned int value)
{
    switch (reg_num)
    {
        case OPL_REG_TIMER1:
            timer1.value = value;
            OPLTimer_CalculateEndTime(&timer1);
            break;

        case OPL_REG_TIMER2:
            timer2.value = value;
            OPLTimer_CalculateEndTime(&timer2);
            break;

        case OPL_REG_TIMER_CTRL:
            if (value & 0x80)
            {
                timer1.enabled = 0;
                timer2.enabled = 0;
            }
            else
            {
                if ((value & 0x40) == 0)
                {
                    timer1.enabled = (value & 0x01) != 0;
                    OPLTimer_CalculateEndTime(&timer1);
                }

                if ((value & 0x20) == 0)
                {
                    timer2.enabled = (value & 0x02) != 0;
                    OPLTimer_CalculateEndTime(&timer2);
                }
            }
            break;

        default:
            OPL_writeReg(emu8950_opl, reg_num, value);
            break;
    }
}

static void OPL_FK_PortWrite(opl_port_t port, unsigned int value)
{
    if (port == OPL_REGISTER_PORT)
    {
        register_num = value;
    }
    else if (port == OPL_REGISTER_PORT_OPL3)
    {
        register_num = value | 0x100;
    }
    else if (port == OPL_DATA_PORT)
    {
        WriteRegister(register_num, value);
    }
}

static void OPL_FK_SetCallback(uint64_t us, opl_callback_t callback,
                               void *data)
{
    OPL_Queue_Push(callback_queue, callback, data,
                   current_time - pause_offset + us);
}

static void OPL_FK_ClearCallbacks(void)
{
    OPL_Queue_Clear(callback_queue);
}

static void OPL_FK_Lock(void)
{
}

static void OPL_FK_Unlock(void)
{
}

static void OPL_FK_SetPaused(int paused)
{
    opl_fk_paused = paused;
}

static void OPL_FK_AdjustCallbacks(unsigned int old_tempo, unsigned int new_tempo)
{
    OPL_Queue_AdjustCallbacks(callback_queue, current_time, old_tempo, new_tempo);
}

opl_driver_t opl_pico_driver =
{
    "frank-dev",
    OPL_FK_Init,
    OPL_FK_Shutdown,
    OPL_FK_PortRead,
    OPL_FK_PortWrite,
    OPL_FK_SetCallback,
    OPL_FK_ClearCallbacks,
    OPL_FK_Lock,
    OPL_FK_Unlock,
    OPL_FK_SetPaused,
    OPL_FK_AdjustCallbacks,
};

// Only OPL_Detect() waits, and it is not called with an emulator.
void OPL_Delay(uint64_t us)
{
    (void)us;
}
