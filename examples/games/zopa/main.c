/* Dangerous Dev in the Z0PA Factory: a platform game for frank-dev, in C,
 * compiled on the board by TinyCC: "run zopa.rsp" (or Enter on it).
 *
 * Dev is building a FRANK and is out of parts. The factory that has them has
 * been overrun by Z0PA fans. Get the parts, mind the boards.
 *
 * Arrows walk, Up aims up, Down aims down; Space (or Alt) jumps; Ctrl (or X)
 * shoots; Z kneels (a shot along the floor, under thrown boards); R reloads;
 * P pauses; M turns the music off and on; Esc pauses too.
 * On the title, D (or waiting) plays a demo; in the game F shows the frame rate.
 * A pad works as well: A jumps, B shoots, X reloads, Y kneels, Start pauses.
 *
 * Everything is made when it starts: the pictures from the pixel art in
 * art.c, the tiles and the backdrop by gfx.c, the sound effects by snd.c (kept
 * in sfx/ after the first run), the music as it plays.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "game.h"

static int tick;

static void flip(void) {
    music_pump();
    fk_gfx_flip();
    tick++;
    pal_cycle(tick);
}
static int wait_key_release(void) {
    for (int i = 0; i < 120; i++) {
        input_poll();
        if (!in.any && !in.esc) return 1;
        flip();
    }
    return 0;
}

/* ---- the loading screen ---- */
static void progress(int pct) {
    fk_gfx_clear(pc('k'));
    text_center(100, "MAKING THE SOUNDS", pc('w'), -1, 1);
    fk_gfx_rect(80, 116, 160, 8, pc('g'));
    fk_gfx_fill(82, 118, 156 * pct / 100, 4, pc('e'));
    text_center(132, "(ONLY THE FIRST TIME)", pc('g'), -1, 1);
    fk_gfx_flip();
}

/* ---- the scenery the title and the tally play over ---- */
static void scenery(int scroll) { backdrop_draw(scroll / 4, 16, scroll / 2, SH); }
static void floor_row(int y, int scroll) {
    for (int x = -(scroll % 16) - 16; x < SW; x += 16) {
        fk_gfx_blit(x, y, 16, 16, tile['%' + 128].px, 16, -1);
        for (int k = 1; y + 16 * k < SH; k++) fk_gfx_blit(x, y + 16 * k, 16, SH - (y + 16 * k) < 16 ? SH - (y + 16 * k) : 16, tile['%'].px, 16, -1);
    }
}

/* ---- the title: a logo on a wave, and a little scene of Dev at work ---- */
static img_t logo1, logo2;
/* the frames shown since the last call (at least 1): the scenes move by these, not by loops */
static int elapsed(void) {
    static unsigned last;
    const unsigned now = fk_frame_count();
    int n = (int)(now - last);
    last = now;
    return n < 1 ? 1 : n > 4 ? 4 : n;
}

/* the title's falling pixels and blood */
#define NBITS 300
static int bx_[NBITS], by_[NBITS], bvx[NBITS], bvy[NBITS], bc[NBITS], blife[NBITS], nbits;
static void bits_from(const img_t *im, int x, int y) {
    nbits = 0;
    for (int py = 0; py < im->h; py++)
        for (int px = py & 1; px < im->w && nbits < NBITS - 40; px += 2)
            if (im->px[py * im->w + px]) {
                bx_[nbits] = (x + px) * 16, by_[nbits] = (y + py) * 16, bc[nbits] = im->px[py * im->w + px];
                bvx[nbits] = (px - im->w / 2) * 2 + rndr(0, 14), bvy[nbits] = -rndr(0, 22) - (im->h - py), blife[nbits] = rndr(40, 80);
                nbits++;
            }
    for (int i = 0; i < 40; i++, nbits++)
        bx_[nbits] = (x + im->w / 2) * 16, by_[nbits] = (y + rndr(8, 20)) * 16, bvx[nbits] = rndr(-10, 40), bvy[nbits] = -rndr(10, 60),
        bc[nbits] = pc(i & 1 ? 'r' : 'R'), blife[nbits] = rndr(120, 200);
}

static int title(void) {
    backdrop_init(0);
    music_play(SONG_TITLE);
    if (!logo1.px) logo1 = text_img2("DANGEROUS DEV", 3, 4, R_GLOW + 8, pc('k')), logo2 = text_img("IN THE Z0PA FACTORY", 2, R_GRN, pc('k'));
    /* the scene: Dev on the left, fans walking in from the right */
    int zx = 400 * 16, zhp = 3, zdead = 0, zflash = 0, zkind = 0, fire_t = 0, scroll = 0, zt = 0;
    const int devx = 40;
    nbits = 0;
    wait_key_release();
    for (int f = 0; f < 256; f += 16) pal_fade(f), flip();
    pal_fade(256);
    elapsed();
    for (int t = 0;;) {
        input_poll();
        if (PRESSED(esc)) return 0;
        if (PRESSED(jump) || PRESSED(enter) || PRESSED(fire)) return 1;
        if (t > 60 * 25 || PRESSED(demo)) return 2;   /* left alone (or D): the demo */
        /* the scene moves on by the frames that went by */
        for (int n = elapsed(); n > 0; n--, t++) {
            scroll++;
            if (fire_t) fire_t--;
            if (zflash) zflash--;
            zt++;
            if (!zdead) {
                zx -= zkind ? 8 : 10;
                const int x = zx >> 4;
                if (x < devx + 150 && !fire_t && x < SW - 30) {
                    fire_t = 24, zhp--, zflash = 4, zx += 16 * 6;
                    sfx_vol(SFX_SHOT, -1, 60);
                    if (zhp <= 0) {
                        zdead = 1, zt = 0;
                        sfx_vol(SFX_ZDIE, x, 60), sfx_vol(SFX_SPLAT, x, 60);
                        bits_from(&spr[zkind ? SP_FAN_WALK1 : SP_ZOM_WALK1][1], zx >> 4, 164);
                    }
                }
                if (fire_t == 12) sfx_vol(SFX_PUMP, -1, 40);
            } else if (zt > 120) zdead = 0, zhp = 3, zx = 400 * 16, zkind = !zkind, zt = 0;
            for (int i = 0; i < nbits; i++) {
                if (blife[i] > 0) blife[i]--;
                if (!bvx[i] && !bvy[i]) continue;
                bvy[i] += 4, bx_[i] += bvx[i], by_[i] += bvy[i];
                if (by_[i] >= 199 * 16) {
                    by_[i] = 199 * 16;
                    if (bvy[i] < 12) bvx[i] = bvy[i] = 0;
                    else bvy[i] = -bvy[i] / 4, bvx[i] /= 3;
                }
            }
        }
        scenery(scroll);
        /* the logo, every row moved by a sine, letters lit by the turning glow */
        for (int y = 0; y < logo1.h; y++) {
            const int off = (int)(sinf(t * 0.05f + y * 0.12f) * 3);
            img_draw_rows(&logo1, (SW - logo1.w) / 2 + off, 18 + y, y, 1);
        }
        img_draw(&logo2, (SW - logo2.w) / 2, 58 + (int)(sinf(t * 0.04f) * 2));
        floor_row(200, scroll);
        /* the fan walks in; Dev shoots when he is near */
        img_t *dv = &spr[fire_t > 14 ? SP_DEV_SHOOT : fire_t > 4 ? SP_DEV_RELOAD : SP_DEV_STAND][0];
        img_draw(dv, devx - (fire_t > 18 ? 2 : 0), 164);
        if (fire_t > 18) img_draw(&spr[SP_FLASH][0], devx + 33, 175);
        if (!zdead) {
            const int sp = zkind ? SP_FAN_WALK1 + (zt / 10) % 4 : SP_ZOM_WALK1 + (zt / 10) % 4;
            img_draw(zflash ? &spr_white[sp][1] : &spr[sp][1], zx >> 4, 164);
        }
        for (int i = 0; i < nbits; i++)
            if (blife[i] > 12 || (blife[i] & 2)) {
                if (blife[i] <= 0) continue;
                if (i >= nbits - 40) fk_gfx_fill(bx_[i] >> 4, by_[i] >> 4, 2, bvy[i] || bvx[i] ? 2 : 1, bc[i]);   /* blood */
                else fk_gfx_pixel(bx_[i] >> 4, by_[i] >> 4, bc[i]);
            }
        /* the words */
        if ((t / 30) & 1) text_center(92, "PRESS SPACE TO START", pc('w'), pc('k'), 1);
        text_center(108, "ARROWS WALK   SPACE JUMPS   CTRL SHOOTS   Z KNEELS", pc('W'), pc('k'), 1);
        text_center(118, "UP AIMS UP   DOWN AIMS DOWN   R RELOADS", pc('W'), pc('k'), 1);
        text_center(128, "P PAUSES   M MUSIC   D DEMO   ESC QUITS", pc('W'), pc('k'), 1);
        text_center(228, "A GAME BY MIKHAIL MATVEEV", pc('W'), pc('k'), 1);
        static int show, loops, rate;
        static unsigned long long since;
        if (PRESSED(fps)) show = !show;
        if (++loops == 60) {
            const unsigned long long now = fk_time_us();
            rate = (int)(60000000ull / (now - since + 1)), since = now, loops = 0;
        }
        if (show) {
            char r[16];
            snprintf(r, sizeof r, "%d FPS", rate);
            text_draw(2, 2, r, pc('l'), pc('k'), 1);
        }
        flip();
    }
}

/* ---- the story, typed out ---- */
static int story(void) {
    static const char *const lines[] = {
        "DEV IS BUILDING A FRANK.",
        "HE HAS RUN OUT OF PARTS.",
        "",
        "THE ONE FACTORY IN SHENZHEN THAT",
        "HAS THEM IS OVERRUN BY Z0PA FANS.",
        "THEY HAVE GONE A BIT ZOMBIE,",
        "AND THEIR BOARDS ARE FULL OF ...",
        "WELL. YOU WILL SEE.",
        "",
        "GRAB THE PARTS. MIND THE BOARDS.",
    };
    const int n = sizeof lines / sizeof lines[0];
    int shown = 0;
    wait_key_release();
    for (int t = 0;; t++) {
        input_poll();
        if (PRESSED(esc)) return 0;
        if (PRESSED(jump) || PRESSED(enter) || PRESSED(fire)) {
            int total = 0;
            for (int i = 0; i < n; i++) total += (int)strlen(lines[i]);
            if (shown >= total) return 1;
            shown = total;
        }
        scenery(t);
        fk_gfx_fill(20, 30, 280, 180, pc('k'));
        fk_gfx_rect(20, 30, 280, 180, pc('Y'));
        fk_gfx_rect(22, 32, 276, 176, pc('G'));
        int left = shown;
        for (int i = 0; i < n; i++) {
            char buf[64];
            int len = (int)strlen(lines[i]);
            if (left < len) len = left;
            if (len < 0) len = 0;
            memcpy(buf, lines[i], (size_t)len), buf[len] = 0;
            left -= (int)strlen(lines[i]);
            text_draw(36, 46 + i * 14, buf, i >= 3 && i <= 7 ? pc('l') : pc('w'), -1, 1);
            if (left < 0) {
                if ((t / 8) & 1) fk_gfx_fill(36 + len * 6, 46 + i * 14, 5, 7, pc('y'));
                break;
            }
        }
        if (t % 2 == 0) {
            const int before = shown;
            shown++;
            int total = 0;
            for (int i = 0; i < n; i++) total += (int)strlen(lines[i]);
            if (shown > total) shown = total;
            if (shown != before && t % 4 == 0) sfx_vol(SFX_SHELL, -1, 20);
        }
        img_draw(&spr[SP_DEV_STAND][0], 250, 164);
        img_draw(&spr[SP_ZOPA + (t / 12) % 3][0], 30, 174);
        text_center(220, "SPACE", pc('g'), -1, 1);
        flip();
    }
}

/* ---- between the levels ---- */
static void tally(int lv, int *score) {
    int total = 0, got = game_parts(&total), kills = game_kills();
    const int bonus = got * 100 + kills * 50 + (got == total ? 5000 : 0);
    int shown = 0, added = 0;
    pal_fade(256);
    music_play(SONG_TALLY);
    wait_key_release();
    for (int t = 0;; t++) {
        input_poll();
        if (t > 60 && added >= bonus && (PRESSED(jump) || PRESSED(enter) || PRESSED(fire))) break;
        scenery(t);
        fk_gfx_fill(30, 30, 260, 150, pc('k'));
        fk_gfx_rect(30, 30, 260, 150, pc('y'));
        char s[64];
        snprintf(s, sizeof s, "%s DONE!", levels[lv].name);
        text_center(42, s, pc('y'), pc('R'), 2);
        snprintf(s, sizeof s, "PARTS PICKED UP   %d / %d", got, total);
        if (t > 20) text_center(72, s, pc('w'), -1, 1);
        snprintf(s, sizeof s, "FANS CURED         %d", kills);
        if (t > 35) text_center(86, s, pc('l'), -1, 1);
        if (t > 50 && got == total) text_center(100, "EVERY PART! +5000", pc('y'), -1, 1);
        if (t > 60 && added < bonus) {
            const int step = bonus / 60 + 1;
            added += step;
            if (added > bonus) added = bonus;
            if (t % 3 == 0) sfx_vol(SFX_PICK, -1, 25);
        }
        shown = *score + added;
        snprintf(s, sizeof s, "BONUS %d", added);
        if (t > 60) text_center(120, s, pc('W'), -1, 1);
        snprintf(s, sizeof s, "%07d", shown);
        if (t > 60) text_center(136, s, pc('y'), pc('k'), 3);
        if (added >= bonus && (t / 20) & 1) text_center(166, "SPACE: ON", pc('w'), -1, 1);
        floor_row(200, t);
        img_draw(&spr[SP_DEV_WALK1 + (t / 6) % 4][0], (t * 2) % (SW + 40) - 30, 164);
        flip();
    }
    *score += bonus;
}

static void big_message(const char *a, const char *b, int col, int frames) {
    wait_key_release();
    for (int t = 0; t < frames; t++) {
        input_poll();
        if (t > 60 && (PRESSED(jump) || PRESSED(enter) || PRESSED(fire) || PRESSED(esc))) break;
        scenery(t);
        fk_gfx_fill(0, 80, SW, 70, pc('k'));
        text_center(92, a, col, pc('k'), 4);
        text_center(130, b, pc('w'), -1, 1);
        flip();
    }
}

/* ---- the end: the FRANK boots ---- */
static void ending(int score) {
    static const char *const boot[] = {
        "FRANK-DEV 0.07 ON A FRANK M2",
        "RP2350B, 2 CORES, 504 MHZ",
        "PSRAM ... 8192 KB OK",
        "HDMI .... 640X480 OK",
        "Z0PA .... NOT FOUND (GOOD)",
        "",
        "READY.",
    };
    wait_key_release();
    music_play(SONG_ENDING);
    for (int t = 0;; t++) {
        input_poll();
        if (t > 400 && (PRESSED(jump) || PRESSED(enter) || PRESSED(fire) || PRESSED(esc))) break;
        scenery(t);
        floor_row(200, 0);
        /* a monitor on a desk, the board beside it, Dev */
        fk_gfx_fill(60, 186, 200, 6, R_WOOD + 5), fk_gfx_fill(60, 192, 200, 2, R_WOOD + 2);
        fk_gfx_fill(70, 40, 190, 130, pc('G')), fk_gfx_fill(74, 44, 182, 116, pc('k'));
        fk_gfx_fill(150, 170, 30, 16, pc('G')), fk_gfx_fill(130, 182, 70, 4, pc('g'));
        const int lines = t / 40 < 7 ? t / 40 : 7;
        for (int i = 0; i < lines; i++) text_draw(80, 52 + i * 12, boot[i], i == 4 ? pc('l') : pc('W'), -1, 1);
        if (lines < 7 && (t / 8) & 1) fk_gfx_fill(80, 52 + lines * 12, 5, 7, pc('W'));
        if (t > 300) {
            text_center(14, "THE END", pc('y'), pc('R'), 2);
            char s[48];
            snprintf(s, sizeof s, "SCORE %07d - THANKS FOR PLAYING!", score);
            text_center(226, s, pc('w'), pc('k'), 1);
        }
        img_draw(&spr[SP_PCB][0], 216, 172);
        img_draw(&spr[t > 300 && (t / 20) & 1 ? SP_DEV_UP : SP_DEV_STAND][0], 26, 164);
        flip();
    }
}

int main(int argc, char **argv) {
    /* SRAM for gfx.c, from the stack; sized at run time, as TinyCC's Thumb
     * code cannot move the stack pointer by so large a constant */
    volatile int pool_n = SRAM_POOL;
    u8 sram[pool_n];
    sram_init(sram, pool_n);
    if (!fk_gfx_open(SW, SH, 8)) return printf("no 320x240 graphics mode\n"), 1;
    fk_gfx_double();
    pal_init();
    rnd_seed((unsigned)fk_time_us() | 1);
    progress(0);
    tiles_init();
    sprites_init();
    snd_init(progress);
    /* run zopa.rsp [LEVEL | boss] [demo]: start there; demo: Dev plays himself */
    int start_level = 0, demo_only = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "boss")) start_level = nlevels - 1, game_at_boss = 1;
        else if (!strcmp(argv[i], "demo")) demo_only = 1;
        else if (atoi(argv[i]) >= 1 && atoi(argv[i]) <= nlevels) start_level = atoi(argv[i]) - 1;
    }
    if (argc > 2 && !strcmp(argv[1], "music")) {   /* run zopa.rsp music N: the songs alone (left, right: the others) */
        static const char *const names[] = {"TITLE", "WAREHOUSE", "STORAGE", "REFLOW LINE", "OVENS", "DANGER", "TALLY", "GAME OVER", "THE END", "THE Z0PA KING"};
        int song = atoi(argv[2]);
        song = song < 0 ? 0 : song > SONG_BOSS ? SONG_BOSS : song;
        music_play(song);
        for (;;) {
            input_poll();
            if (PRESSED(esc) || PRESSED(enter)) break;
            if (PRESSED(left) || PRESSED(right)) song = (song + (in.right ? 1 : SONG_BOSS)) % (SONG_BOSS + 1), music_play(song);
            fk_gfx_clear(pc('k'));
            text_center(100, names[song], pc('y'), pc('R'), 2);
            text_center(130, "LEFT, RIGHT: THE OTHER SONGS   ESC: OUT", pc('W'), -1, 1);
            flip();
        }
        fk_gfx_close();
        return 0;
    }
    if (demo_only) {
        int sc = 0, lv_ = 3;
        game_demo = 1;
        game_run(start_level, &sc, &lv_);
        fk_sound_stop(-1);
        fk_gfx_close();
        return 0;
    }
    for (;;) {
        pal_fade(0);
        const int choice = title();
        if (!choice) break;
        if (choice == 2) {
            int sc = 0, lv_ = 3;
            game_demo = 1;
            game_run(0, &sc, &lv_);
            game_demo = 0;
            continue;
        }
        if (start_level == 0 && !story()) continue;
        int score = 0, lives = 3, lv = start_level, r = 1;
        while (lv < nlevels) {
            r = game_run(lv, &score, &lives);
            pal_fade(256);
            backdrop_init(lv);
            if (r <= 0) break;
            tally(lv, &score);
            lv++;
        }
        if (r == 0) music_play(SONG_GAMEOVER), big_message("GAME OVER", "THE Z0PA FANS WIN THIS ONE", pc('r'), 400);
        else if (r == 1) ending(score);
    }
    fk_sound_stop(-1);
    fk_gfx_close();
    return 0;
}
