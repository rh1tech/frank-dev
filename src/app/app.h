/*
 * frank-dev — the PicoMite's loadable programs (.app): its V8 loader's file
 * format and services (third_party/picomite/loader/pmimg.h, MIT), so the
 * programs built for it run here as they are.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>

/* the file is a .app (its header's magic): false for anything else */
bool app_is_app(const char *path);
/* Load and run one: argv[0] is its path, the rest its words. cwd: the
 * directory relative names are taken from. Returns its exit code, or -1 if it
 * was refused (the reason printed) or stopped. */
int app_run(const char *cwd, int argc, char **argv);
