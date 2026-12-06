/* frank-prince's HDMI driver: here a 320x240x8 frame of fk_gfx_open() */
#pragma once
#include "frank_prince.h"
#include <stdbool.h>
void graphics_set_buffer(uint8_t *buffer);
uint8_t *graphics_get_buffer(void);
uint32_t graphics_get_width(void);
uint32_t graphics_get_height(void);
void graphics_set_palette(uint8_t i, uint32_t color888);
void graphics_restore_sync_colors(void);
void graphics_set_fade_level(uint8_t fade_level, uint16_t which_rows);
uint8_t graphics_get_fade_level(void);
void graphics_set_loading_mode(bool enable);
bool graphics_get_loading_mode(void);
void graphics_set_bgcolor(uint32_t color888);
uint32_t graphics_get_hdmi_irq_count(void);
uint32_t graphics_get_hdmi_underrun_count(void);
uint32_t graphics_get_buffer_swap_count(void);
