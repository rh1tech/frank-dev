/*
 * frank-dev on the desktop (SDL2): the commander, the viewer and the IDE run
 * as they do on the board, from the same sources, with a host directory for
 * the card. TinyCC compiles (its code is Thumb-2), but programs run on the
 * board only.
 *
 *   cmake -S host -B build-host && cmake --build build-host
 *   build-host/frank_dev_host [-sd DIR] [-scale N]
 *
 * frank-sdk's host layer (frank-sdk/host/frank_host.c: the platform, audio,
 * keys, the console on the terminal, the card as a directory) is included
 * here whole, its main() renamed, because frank-dev's screen is not
 * frank_video's 320x240: it is psx_video's 640x480 or 800x600 of BGR555 lines
 * (src/video/vid.c). This file is psx_video on SDL and the window's loop.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define main frank_sdk_host_main
#include "frank_host.c"
#undef main

#include "psx_video.h"

/* ---- psx_video: the line callback, called for every line of a frame ---- */

static psxv_line_cb_t line_cb;
static psxv_vsync_cb_t vsync_cb;
static volatile int out_w = 640, out_h = 480;
volatile uint32_t psxv_frame_count;

void psxv_init(void) {}
void psxv_set_line_callback(psxv_line_cb_t cb) { line_cb = cb; }
void psxv_set_vsync_callback(psxv_vsync_cb_t cb) { vsync_cb = cb; }
bool psxv_set_mode(int w, int h) {
    out_w = w, out_h = h;
    return true;
}
int psxv_out_w(void) { return out_w; }
int psxv_out_h(void) { return out_h; }
void psxv_set_dvi_mode(bool enabled) { (void)enabled; }
bool psxv_get_dvi_mode(void) { return false; }
void psxv_set_audio_sample_rate(uint32_t rate) { (void)rate; }
void psxv_start(void) {
    for (;;) usleep(100000);
}
uint32_t psxv_beam_line(void) { return 0; }

/* ---- "~C shot FILE.bmp~": the window as it is, for scripted checks ---- */

static char shot_path[512];
static volatile bool shot_want;

static void cmd_shot(const char *a) {
    while (*a == ' ') a++;
    snprintf(shot_path, sizeof shot_path, "%s", *a ? a : "frank-dev.bmp");
    shot_want = true;
    while (shot_want) usleep(10000);
    printf("shot: %s\n", shot_path);
}

/* ---- the window ---- */

static uint32_t bgr555_argb(uint16_t p) {
    const uint32_t r = p & 31, g = (p >> 5) & 31, b = (p >> 10) & 31;
    return 0xFF000000u | (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}

int main(int argc, char **argv) {
    int scale = 1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-sd") && i + 1 < argc) host_sd_root = argv[++i];
        else if (!strcmp(argv[i], "-scale") && i + 1 < argc) scale = atoi(argv[++i]);
    }
    if (scale < 1) scale = 1;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    int w = out_w, h = out_h;
    SDL_Window *win = SDL_CreateWindow("frank-dev", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w * scale,
                                       h * scale, 0);
    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, PSXV_OUT_W,
                                         PSXV_OUT_H);
    frank_console_add("shot", cmd_shot, "FILE.bmp: the window as a picture (desktop build)");
    pthread_t t;
    pthread_create(&t, NULL, stdin_thread, NULL);
    pthread_detach(t);
    pthread_create(&t, NULL, app_thread, NULL);
    pthread_detach(t);

    static uint32_t px[PSXV_OUT_H][PSXV_OUT_W];
    while (!frank_exit_requested) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) frank_exit_requested = true;
            else if ((e.type == SDL_KEYDOWN && !e.key.repeat) || e.type == SDL_KEYUP) {
                const uint8_t k = (uint8_t)e.key.keysym.scancode;
                const bool down = e.type == SDL_KEYDOWN;
                if (k >= 0xE0 && k <= 0xE7) mods = down ? (mods | 1u << (k - 0xE0)) : (mods & ~(1u << (k - 0xE0)));
                if (kw - kr < 64) keys[kw++ % 64] = (frank_key_t){k, down, mods};
            } else if (e.type == SDL_MOUSEMOTION) {
                mdx += e.motion.xrel, mdy += e.motion.yrel, mmoved = true;
            } else if (e.type == SDL_MOUSEWHEEL) {
                mwheel += e.wheel.y, mmoved = true;
            } else if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) {
                const uint8_t bit = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : 4;
                mbuttons = e.type == SDL_MOUSEBUTTONDOWN ? (mbuttons | bit) : (mbuttons & ~bit);
                mmoved = true;
            }
        }
        if (out_w != w || out_h != h) {         /* a mode change: the window follows */
            w = out_w, h = out_h;
            SDL_SetWindowSize(win, w * scale, h * scale);
        }
        for (int y = 0; y < h; y++) {
            psxv_line_t l = {0};
            if (line_cb) line_cb((uint32_t)y, &l);
            uint32_t *d = px[y];
            if (!l.pixels) {
                for (int x = 0; x < w; x++) d[x] = 0xFF000000u;
            } else if (l.mode == PSXV_LINE_NATIVE) {
                for (int x = 0; x < w; x++) d[x] = bgr555_argb(l.pixels[x]);
            } else {
                for (int x = 0; x < w; x++) d[x] = bgr555_argb(l.pixels[x >> 1]);
            }
        }
        SDL_UpdateTexture(tex, NULL, px, sizeof px[0]);
        if (shot_want) {
            SDL_Surface *sf = SDL_CreateRGBSurfaceWithFormatFrom(px, w, h, 32, sizeof px[0], SDL_PIXELFORMAT_ARGB8888);
            if (sf) SDL_SaveBMP(sf, shot_path), SDL_FreeSurface(sf);
            shot_want = false;
        }
        const SDL_Rect src = {0, 0, w, h};
        SDL_RenderCopy(ren, tex, &src, NULL);
        SDL_RenderPresent(ren);   /* waits for the display's vsync */
        frames++, psxv_frame_count++;
        if (vsync_cb) vsync_cb();
        SDL_AudioDeviceID dev = audio_dev;
        if (dev) {
            uint32_t buf[2048];
            unsigned n = 0;
            while (ar != aw && n < 2048 && SDL_GetQueuedAudioSize(dev) < 8192) buf[n++] = aring[ar++ % RING];
            if (n) SDL_QueueAudio(dev, buf, n * 4);
        }
    }
    SDL_Quit();
    return 0;
}
