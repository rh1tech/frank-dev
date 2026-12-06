#pragma once
void ps2kbd_init(void);
void ps2kbd_tick(void);
int ps2kbd_get_key(int *pressed, int *scancode, int *modifier);
int ps2kbd_is_key_pressed(int scancode);
int ps2kbd_events_pending(void);
