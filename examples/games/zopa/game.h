/* Dangerous Dev in the Z0PA Factory: what the parts share.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef GAME_H
#define GAME_H
#include <fk.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SW 320
#define SH 240
#define VH 208          /* the view; the panel below it */
#define TS 16

typedef unsigned char u8;

typedef struct {
    short w, h;
    u8 *px;             /* w*h palette indices, 0 transparent */
} img_t;

/* ---- the palette ---- */
/* the art's colours, one letter each (art strings), from index 1 */
int pc(int ch);                         /* the index of an art letter */
#define C_KEY 0
#define C_BLACK 1
enum { R_BRICK = 64, R_CONC = 72, R_STEEL = 80, R_WOOD = 88, R_BACK = 96, R_GLOW = 128, R_CYC = 144, R_HUD = 176, R_GRN = 184 };
/* the colours that turn: conveyors (4), molten solder (8), neon (4) */
#define CY_BELT R_CYC
#define CY_MELT (R_CYC + 4)
#define CY_NEON (R_CYC + 12)
#define CY_LED (R_CYC + 13)
void pal_init(void);
void pal_cycle(int t);
void pal_backdrop(int level);
void pal_fade(int level);              /* 0 black .. 256 full */
void pal_flash(int amount);            /* white flash 0..256 over everything */

/* ---- pictures ---- */
img_t img_new(int w, int h);
img_t img_art(const char *const *rows, int h);    /* from art strings */
img_t img_flip(img_t a);
img_t img_white(img_t a, int c);         /* the same shape in one colour */
void img_draw(const img_t *im, int x, int y);
void img_draw_rows(const img_t *im, int x, int y, int y0, int n);

/* the sprites */
enum {
    SP_DEV_STAND, SP_DEV_WALK1, SP_DEV_WALK2, SP_DEV_WALK3, SP_DEV_WALK4, SP_DEV_JUMP, SP_DEV_FALL, SP_DEV_SHOOT,
    SP_DEV_UP, SP_DEV_DUCK, SP_DEV_RELOAD, SP_DEV_HURT, SP_DEV_LOAD, SP_DEV_KNEEL, SP_DEV_DEAD,
    SP_ZOM_WALK1, SP_ZOM_WALK2, SP_ZOM_WALK3, SP_ZOM_WALK4, SP_ZOM_ATK1, SP_ZOM_ATK2, SP_ZOM_DEAD,
    SP_FAN_WALK1, SP_FAN_WALK2, SP_FAN_WALK3, SP_FAN_WALK4, SP_FAN_THROW1, SP_FAN_THROW2, SP_FAN_DEAD,
    SP_ZOPA, SP_ZOPA2, SP_ZOPA3, SP_ZOPA_DEAD,
    SP_DRONE1, SP_DRONE2, SP_CHIP1, SP_CHIP2, SP_SUPER1, SP_SUPER2, SP_SUPER3, SP_SUPER4, SP_SUPER_ATK, SP_SUPER_SLAM,
    SP_SHELL_SMALL, SP_KING1, SP_KING2, SP_KING3,
    SP_DEV_ROT0, SP_DEV_ROT6 = SP_DEV_ROT0 + 6,          /* Dev toppling: 0..90 degrees in 15s, 36x36 */
    SP_DEV_PROT0, SP_DEV_PROT6 = SP_DEV_PROT0 + 6,       /* the same, covered in it */
    SP_DEV_CHAR, SP_DEV_POOP, SP_DEV_CAP,
    SP_BOARD1, SP_BOARD2, SP_BOARD3, SP_BOARD4,
    SP_RES, SP_CAP, SP_CER, SP_LED, SP_XTAL, SP_DIP, SP_RP2350, SP_PSRAM, SP_HDMI, SP_PCB, SP_COFFEE,
    SP_FLASH, SP_FLASH_UP, SP_FLASH_DOWN, SP_SHELL, SP_HEART, SP_HEART0, SP_FACE, SP_FLAG0, SP_FLAG1,
    SP_N
};
extern img_t spr[SP_N][2];              /* [sprite][0 right, 1 left] */
extern img_t spr_white[SP_N][2];        /* hit flashes */
extern u8 rot_bottom[7];
extern img_t dev_ghost[SP_DEV_DEAD][2][2];   /* Dev with every other pixel left out: [sprite][facing][phase] */                 /* the lowest row of each toppling frame */
void sprites_init(void);
#define DEV_W 34   /* Dev's frames: room in front for the shotgun */
void dev_puppet(void);                   /* puppet.c: Dev's body, posed (after sprites_init's head) */
void dev_fall_pose(img_t *out);          /* his body for falling down dead: no gun, arms down */
void fan_puppets(void);                  /* puppet.c: the Z0PA fans' bodies, the same way */

/* the tiles: 16x16, by the map's letters */
#define NTILE 256
extern img_t tile[NTILE];
extern u8 tile_solid[NTILE];             /* 1 solid, 2 one-way from above, 3 hazard, 4 conveyor left, 5 right */
extern u8 tile_opaque[NTILE];
void tiles_init(void);
extern img_t backdrop;                   /* 320 x 256, the far layer */
extern img_t midlayer;                   /* 320 x 208, keyed, the near pillars */
void backdrop_init(int level);
void backdrop_draw(int fx, int fy, int nx, int rows);
int backdrop_rows(void);
extern u8 backdrop_hidden[SH];
void sram_init(u8 *p, int size);
void tiles_to_sram(const u8 *used);
#define SRAM_POOL (320 * 96 + 256 * 32)

/* the font: 5x7 capitals and figures, in 6x8 cells */
int text_w(const char *s, int scale);
void text_draw(int x, int y, const char *s, int c, int shadow, int scale);
void text_center(int y, const char *s, int c, int shadow, int scale);
img_t text_img(const char *s, int scale, int c, int outline);
img_t text_img2(const char *s, int sx, int sy, int c, int outline);

/* ---- sound ---- */
enum {
    SFX_SHOT, SFX_PUMP, SFX_SHELL, SFX_EMPTY, SFX_JUMP, SFX_LAND, SFX_PICK, SFX_KEYITEM, SFX_GROAN, SFX_SPLAT,
    SFX_ZDIE, SFX_THROW, SFX_HURT, SFX_PLOP, SFX_FART, SFX_CRUNCH, SFX_DIE, SFX_DOOR, SFX_CHECK, SFX_BUZZ,
    SFX_RICO, SFX_COFFEE, SFX_WIN, SFX_DIVE, SFX_CHIRP, SFX_STOMP, SFX_ROAR, SFX_SIZZLE, SFX_N
};
void snd_init(void (*progress)(int pct));
void sfx(int id, int x);                  /* x: where in the level (for the pan), -1 centred */
void sfx_vol(int id, int x, int vol);
int sfx_loop(int id, int vol, int pan);
void sfx_change(int voice, int vol, int pan);
void sfx_stop(int voice);
enum { SONG_TITLE, SONG_WAREHOUSE, SONG_STORAGE, SONG_REFLOW, SONG_OVEN, SONG_DANGER, SONG_TALLY, SONG_GAMEOVER, SONG_ENDING, SONG_BOSS };
void music_play(int song);                /* -1 none */
void music_area(int song);                /* the song this part of the level wants: changed on the beat */
void music_pump(void);
extern int music_on;
extern int cam_x;                          /* for the pan */

/* ---- the levels ---- */
#define MAXW 200
#define MAXH 40
typedef struct {
    const char *name, *sub;
    int w, h;
    const char *const *rows;
    int need[3];                           /* the parts the exit wants (SP_*), -1 none */
} level_def_t;
extern const level_def_t levels[];
extern const int nlevels;
extern u8 map[MAXH][MAXW];
extern int map_w, map_h;
int tile_at(int tx, int ty);
int solid_at(int px, int py);              /* pixel position: the tile's kind */

/* ---- the game ---- */
int game_run(int level, int *score, int *lives);  /* 1 done, 0 game over, -1 quit */
unsigned rnd(void);
void rnd_seed(unsigned s);
int rndr(int lo, int hi);

/* ---- input ---- */
typedef struct { int left, right, up, down, jump, fire, reload, pause, esc, any, enter, fps, demo, kneel; } input_t;
extern input_t in, in_prev;
void input_poll(void);
#define PRESSED(f) (in.f && !in_prev.f)


int game_kills(void);
extern int game_demo, game_at_boss;
int game_parts(int *total);
#endif
