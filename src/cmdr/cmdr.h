/*
 * frank-dev — the commander: two file panels in the manner of Volkov
 * Commander, a command line with a small shell, a viewer.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <stdbool.h>

/* Never returns: the commander is the system's main loop. */
void cmdr_run(void) __attribute__((noreturn));

/* F3: the viewer, full screen, until Esc */
void cmdr_view(const char *path);

/* The user screen (where programs print, behind the panels) for the IDE:
 * put on the screen with the terminal in it, and saved back after. */
void cmdr_user_enter(void);
void cmdr_user_leave(void);

/* The shell: one command line (CP866), in the directory cwd (UTF-8, changed
 * by "cd"); output goes to the terminal. */
void sh_exec(const char *line, char *cwd);
/* the active panel's directory changed from the shell: the panels follow */
extern bool sh_cwd_changed;
/* A UF2 firmware run (frank/launch.h): checked, confirmed, written into the
 * flash with a progress bar, started. Returns when it was not (refused,
 * cancelled, failed). */
void cmdr_launch_uf2(const char *path);
/* the same without asking first: a firmware just made, its launch already chosen (the IDE) */
void cmdr_launch_uf2_now(const char *path);
