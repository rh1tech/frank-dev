// The OPL driver for frank-dev (opl_fk.c). GPL-2.0-or-later.
#ifndef OPL_FK_H
#define OPL_FK_H

#include <stdint.h>

// The emulator's rate: the OPL2's own (3.58 MHz / 72).
#define OPL_FK_RATE 49716

// The music for the next n samples, added to acc (mono).
void OPL_FK_Mix(int32_t *acc, unsigned int n);

#endif
