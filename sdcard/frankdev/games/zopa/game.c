/* Dangerous Dev: a level being played.
 * Positions are in sixteenths of a pixel; the camera and the drawing in pixels.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "game.h"

#define SUB 16
#define GRAV 6          /* enemies, things thrown, Dev falling */
#define MAXFALL 112
/* Dev: a jump that rises on gentle gravity, hangs at its top while the key is
 * held, and comes down a little faster, never too fast to aim a landing; let
 * go early and gravity grows (a short hop, not a sudden stop) */
#define JUMPV 98
#define G_UP 5
#define G_HANG 3        /* near the top, the key held */
#define G_CUT 12        /* rising, the key let go */
#define G_FALL 6
#define DEV_MAXFALL 84
#define WALK 28
#define ACC_GROUND 4
#define ACC_TURN 9      /* pushing against the way he moves */
#define DEC_GROUND 5
#define ACC_AIR 4
#define DEC_AIR 2
#define HP_MAX 4
#define AMMO_MAX 8
#define SUPER_HP 22
#define BOSS_HP 300

unsigned rnd_state = 0x2545F491;
unsigned rnd(void) {
    rnd_state ^= rnd_state << 13, rnd_state ^= rnd_state >> 17, rnd_state ^= rnd_state << 5;
    return rnd_state;
}
void rnd_seed(unsigned s) { rnd_state = s ? s : 1; }
int rndr(int lo, int hi) { return lo + (int)(rnd() % (unsigned)(hi - lo + 1)); }

/* ---- the input: keys held, and pad 0 ---- */
input_t in, in_prev;
static u8 held[256], tapped[256];
#define K(h) (held[h] | tapped[h])   /* held now, or pressed since the last poll (a tap shorter than a frame) */
void input_poll(void) {
    fk_keyev_t e;
    memset(tapped, 0, sizeof tapped);
    while (fk_key_event(&e)) {
        held[e.hid] = e.down;
        if (e.down) tapped[e.hid] = 1;
    }
    fk_key_t k;
    while (fk_key_get(&k)) {}
    const unsigned p = fk_pad(0);
    in_prev = in;
    in.left = K(0x50) || (p & FK_PAD_LEFT);
    in.right = K(0x4F) || (p & FK_PAD_RIGHT);
    in.up = K(0x52) || (p & FK_PAD_UP);
    in.down = K(0x51) || (p & FK_PAD_DOWN);
    in.jump = K(0x2C) || K(0xE2) || K(0xE6) || (p & FK_PAD_A);
    in.kneel = K(0x1D) || (p & FK_PAD_Y);   /* Z */
    in.fire = K(0xE0) || K(0xE4) || K(0x1B) || (p & FK_PAD_B);
    in.reload = K(0x15) || (p & FK_PAD_X);
    in.pause = K(0x13) || (p & FK_PAD_START);
    in.esc = K(0x29) || (p & FK_PAD_SELECT);
    in.enter = K(0x28) || K(0x58);
    in.fps = K(0x09);
    in.demo = K(0x07);
    in.any = in.jump || in.fire || in.enter || in.pause;
    if (K(0x10) && !held[0xFF]) music_on = !music_on, fk_audio_close(), fk_audio_open(22050);   /* M */
    held[0xFF] = (u8)K(0x10);
}

/* ---- the things in the level ---- */
enum { E_NONE, E_ZOMBIE, E_FAN, E_ZOPA, E_DRONE, E_CHIP, E_SUPER, E_BOSS, E_BOARD, E_BLOB, E_ITEM, E_DOOR, E_FLAG };
typedef struct {
    int kind, x, y, vx, vy, w, h;
    int hp, dir, state, t, anim, flash, ground, item, home, cool;
} ent_t;
#define NENT 160
static ent_t ent[NENT];

/* Dev */
static struct {
    int x, y, vx, vy, dir, ground, coyote, jbuf, hp, inv, ammo, reload_t, fire_t, duck, aimup, anim;
    int dead_t, recoil, check_x, check_y, land_t, conv, pump_t;
    int dcause, surface;   /* how Dev died (D_*); the solder's top he sinks into */
    int hit_t;             /* frames left of the white flash of a hit */
    int kneel;             /* down on a knee (Z): lower, a shot along the floor */
} pl;

/* the shot */
typedef struct { int x, y, vx, vy, life; } pellet_t;
#define NPEL 48
static pellet_t pel[NPEL];

/* particles */
enum { PT_DOT, PT_BLOCK, PT_SMOKE, PT_SHELL, PT_SPARK, PT_FLY, PT_STINK, PT_PIX, PT_BLOOD, PT_GUN };
typedef struct { int x, y, vx, vy, life, max, c, kind; } part_t;
#define NPART 900
static part_t part[NPART];
static int part_next;

typedef struct { int x, y, t; char s[32]; int c; } popup_t;
#define NPOP 12
static popup_t pop[NPOP];

static int cam_xf, cam_yf, cam_y, shake, look;
static int score_, lives_, level_;
static int have[3], need_n;
static const level_def_t *L;
static int frame, door_open, door_anim, won, intro_t, paused, quit;
static int fly_voice = -1;
static int kills, parts_got, parts_total;
static int show_fps, flash_t;
enum { D_HIT, D_MELT, D_POOP };
static int next_cause;   /* what the next hurt() is, if it kills */
#define DEATH_FRAMES 150
/* the Z0PA King: his arena's gate, whether the fight is on */
static ent_t *boss;
static int boss_active, boss_intro, boss_dead, gate_x;
static short gate_y[MAXH];
static int gate_n;
int game_at_boss;   /* start by the arena (run zopa.rsp boss) */
static int prof[8], profs[2][8], work2[2], peak, peak_shown, peak_at;   /* microseconds: logic, backdrop, near layer, tiles, things, hud, music */
static unsigned long long prof_t;
#define PROF(i) do { const unsigned long long n_ = fk_time_us(); prof[i] = (int)(n_ - prof_t); prof_t = n_; } while (0)

/* ---- particles ---- */
static part_t *spawn(int kind, int x, int y, int vx, int vy, int life, int c) {
    part_t *p = &part[part_next];
    part_next = (part_next + 1) % NPART;
    p->kind = kind, p->x = x, p->y = y, p->vx = vx, p->vy = vy, p->life = p->max = life, p->c = c;
    return p;
}
static void burst(int x, int y, int n, int kind, int c0, int nc, int speed, int life) {
    for (int i = 0; i < n; i++)
        spawn(kind, x, y, rndr(-speed, speed), rndr(-speed - speed / 2, speed / 3), life + rndr(0, life / 2), c0 + rndr(0, nc - 1));
}
static void popup(int x, int y, const char *s, int c) {
    for (int i = 0; i < NPOP; i++)
        if (pop[i].t <= 0) {
            pop[i].x = x, pop[i].y = y, pop[i].t = 50, pop[i].c = c;
            snprintf(pop[i].s, sizeof pop[i].s, "%s", s);
            return;
        }
}
/* a body comes apart: every other pixel of its picture crumbles and falls,
 * with blood that splashes and stays on the floor a while (x, y: the picture's corner) */
static void dissolve(const img_t *im, int x, int y, int dir) {
    for (int py = 0; py < im->h; py++)
        for (int px = (py & 1); px < im->w; px += 2) {
            const int c = im->px[py * im->w + px];
            if (!c) continue;
            spawn(PT_PIX, (x + px) * SUB, (y + py) * SUB, (px - im->w / 2) * 2 + dir * rndr(0, 14) + rndr(-6, 6),
                  -rndr(0, 22) - (im->h - py), rndr(40, 80), c);
        }
    for (int i = 0; i < 44; i++)
        spawn(PT_BLOOD, (x + im->w / 2 + rndr(-4, 4)) * SUB, (y + rndr(8, 20)) * SUB, dir * rndr(0, 40) + rndr(-24, 24),
              -rndr(10, 60), rndr(150, 260), i & 1 ? pc('r') : pc('R'));
}
static void add_score(int n, int x, int y) {
    char s[12];
    score_ += n;
    snprintf(s, sizeof s, "+%d", n);
    popup(x, y, s, pc('y'));
}

/* ---- collisions with the map ---- */
static int blocks(int px, int py) { const int k = solid_at(px, py); return k == 1 || k == 4 || k == 5; }
/* moves a box (sub-pixels) by vx, vy; returns bits: 1 hit a side, 2 landed, 4 hit its head */
static int move_box(int *x, int *y, int w, int h, int vx, int vy, int *ground) {
    int r = 0;
    if (vx) {
        int nx = *x + vx;
        const int px = vx > 0 ? (nx >> 4) + w - 1 : nx >> 4;
        const int top = *y >> 4, bot = (*y >> 4) + h - 1;
        int hit = 0;
        for (int yy = top; yy <= bot; yy += 8) hit |= blocks(px, yy);
        hit |= blocks(px, bot);
        if (hit) {
            if (vx > 0) nx = (((px >> 4) << 4) - w) << 4;
            else nx = (((px >> 4) + 1) << 4) << 4;
            r |= 1;
        }
        *x = nx;
    }
    *ground = 0;
    if (vy >= 0) {
        const int oldbot = (*y >> 4) + h - 1;
        int ny = *y + vy;
        /* rounded up: a box at rest moves less than a pixel a frame down, and must still meet the floor */
        const int bot = ((ny + SUB - 1) >> 4) + h - 1, l = *x >> 4, rr = (*x >> 4) + w - 1;
        int hit = 0;
        for (int xx = l; xx <= rr; xx += 6) {
            const int k = solid_at(xx, bot);
            if (k == 1 || k == 4 || k == 5 || (k == 2 && oldbot < ((bot >> 4) << 4))) hit = 1;
        }
        {
            const int k = solid_at(rr, bot);
            if (k == 1 || k == 4 || k == 5 || (k == 2 && oldbot < ((bot >> 4) << 4))) hit = 1;
        }
        if (hit) ny = ((((bot >> 4) << 4) - h) << 4), r |= 2, *ground = 1;
        *y = ny;
    } else {
        int ny = *y + vy;
        const int top = ny >> 4, l = *x >> 4, rr = (*x >> 4) + w - 1;
        int hit = blocks(rr, top);
        for (int xx = l; xx <= rr; xx += 6) hit |= blocks(xx, top);
        if (hit) ny = (((top >> 4) + 1) << 4) << 4, r |= 4;
        *y = ny;
    }
    return r;
}
static int overlap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh) {
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

/* ---- loading the level ---- */
static ent_t *new_ent(int kind, int tx, int ty) {
    for (int i = 0; i < NENT; i++)
        if (ent[i].kind == E_NONE) {
            ent_t *e = &ent[i];
            memset(e, 0, sizeof *e);
            e->kind = kind, e->dir = 1;
            e->x = tx * 16 * SUB, e->y = ty * 16 * SUB;
            return e;
        }
    return NULL;
}
static int item_of(int ch) {
    switch (ch) {
        case 'r': return SP_RES;
        case 'c': return SP_CAP;
        case 'e': return SP_CER;
        case 'l': return SP_LED;
        case 'x': return SP_XTAL;
        case 'i': return SP_DIP;
        case '1': return SP_RP2350;
        case '2': return SP_PSRAM;
        case '3': return SP_HDMI;
        case '4': return SP_PCB;
        case 'h': return SP_COFFEE;
    }
    return -1;
}
static int item_score(int sp) {
    switch (sp) {
        case SP_RES: return 50;
        case SP_CER: return 75;
        case SP_CAP: return 100;
        case SP_LED: return 150;
        case SP_XTAL: return 250;
        case SP_DIP: return 500;
        case SP_COFFEE: return 100;
    }
    return 2000;
}
static void load(int lv) {
    L = &levels[lv];
    map_w = L->w, map_h = L->h;
    memset(ent, 0, sizeof ent);
    memset(part, 0, sizeof part);
    memset(pel, 0, sizeof pel);
    memset(pop, 0, sizeof pop);
    parts_total = parts_got = kills = 0;
    boss = NULL, boss_active = boss_intro = boss_dead = 0, gate_n = 0;
    for (int y = 0; y < map_h; y++)
        for (int x = 0; x < map_w; x++) {
            const int ch = (int)strlen(L->rows[y]) > x ? L->rows[y][x] : ' ';
            int t = ch;
            ent_t *e;
            const int it = item_of(ch);
            if (it >= 0) {
                e = new_ent(E_ITEM, x, y);
                e->item = it, e->w = 14, e->h = 14, e->x += SUB, e->t = rndr(0, 60);
                parts_total++;
                t = ' ';
            }
            switch (ch) {
                case 'P':
                    pl.x = x * 16 * SUB + 3 * SUB, pl.y = (y * 16 - 12) * SUB, t = ' ';
                    pl.check_x = pl.x, pl.check_y = pl.y;
                    break;
                case 'z':
                case 'f':
                    e = new_ent(ch == 'z' ? E_ZOMBIE : E_FAN, x, y);
                    e->w = 12, e->h = 28, e->y -= 12 * SUB, e->hp = ch == 'z' ? 5 : 4, e->dir = -1;
                    e->home = e->x, e->cool = rndr(60, 120), t = ' ';
                    break;
                case 'd':   /* a drone, hovering where it is */
                    e = new_ent(E_DRONE, x, y);
                    e->w = 16, e->h = 10, e->hp = 2, e->home = e->x, e->item = e->y, e->cool = rndr(90, 160), t = ' ';
                    break;
                case 'n':   /* a fake chip */
                    e = new_ent(E_CHIP, x, y);
                    e->w = 12, e->h = 8, e->y += 8 * SUB, e->hp = 1, e->dir = -1, e->cool = 40, t = ' ';
                    break;
                case 'S':   /* the superfan */
                    e = new_ent(E_SUPER, x, y);
                    e->w = 20, e->h = 44, e->y -= 28 * SUB, e->hp = SUPER_HP, e->dir = -1, e->cool = 90, t = ' ';
                    break;
                case 'Q':
                    e = new_ent(E_BOSS, x, y);
                    e->w = 56, e->h = 62, e->x -= 28 * SUB, e->y = (y * 16 + 16 - 62) * SUB, e->hp = BOSS_HP, e->dir = -1;
                    e->home = e->x, e->cool = 90, e->item = 300, boss = e, t = ' ';
                    break;
                case 'J':
                    gate_x = x, gate_y[gate_n++] = (short)y, t = ' ';
                    break;
                case 'Z':
                    e = new_ent(E_ZOPA, x, y);
                    e->w = 30, e->h = 22, e->y -= 6 * SUB, e->hp = 10, e->cool = rndr(60, 150), t = ' ';
                    break;
                case 'D':
                    e = new_ent(E_DOOR, x, y);
                    e->w = 32, e->h = 48, e->y -= 32 * SUB, t = ' ';
                    break;
                case 'K':
                    e = new_ent(E_FLAG, x, y);
                    e->w = 16, e->h = 40, e->y -= 24 * SUB, t = ' ';
                    break;
            }
            /* a top edge where nothing solid is above */
            if (t < 128 && tile[t + 128].px && y > 0) {
                const int above = (int)strlen(L->rows[y - 1]) > x ? L->rows[y - 1][x] : ' ';
                if (!tile_solid[above] || above == '=' || item_of(above) >= 0 || strchr("PzfZDKdnSQJ", above)) t += 128;
            }
            if (t != ' ' && !tile[t].px) t = ' ';
            map[y][x] = (u8)t;
        }
    need_n = 0;
    for (int i = 0; i < 3; i++) have[i] = 0, need_n += L->need[i] >= 0;
    backdrop_init(lv);
    static u8 used[NTILE];
    memset(used, 0, sizeof used);
    for (int y = 0; y < map_h; y++)
        for (int x = 0; x < map_w; x++) used[map[y][x]] = 1;
    used[' '] = 0;
    tiles_to_sram(used);
}

static void gate(int shut);
static void respawn(void) {
    if (boss && boss_active) {   /* the fight starts over */
        boss_active = boss_intro = 0;
        boss->hp = BOSS_HP, boss->x = boss->home, boss->state = 0, boss->cool = 90, boss->item = 300, boss->vx = 0, boss->dir = -1;
        for (int i = 0; i < NENT; i++)
            if (ent[i].kind == E_BOARD || ent[i].kind == E_BLOB || (ent[i].kind == E_CHIP && (ent[i].x >> 8) > gate_x)) ent[i].kind = E_NONE;
        gate(0);
    }
    pl.x = pl.check_x, pl.y = pl.check_y, pl.vx = pl.vy = 0, pl.dir = 1;
    pl.hp = HP_MAX, pl.inv = 90, pl.ammo = AMMO_MAX, pl.reload_t = 0, pl.dead_t = 0, pl.duck = 0, pl.kneel = 0, pl.hit_t = 0;
    for (int i = 0; i < 24; i++)   /* he comes back in a shower of sparkles */
        spawn(PT_SPARK, ((pl.x >> 4) + 5 + rndr(-10, 10)) * SUB, ((pl.y >> 4) + rndr(0, 28)) * SUB, rndr(-12, 12), -rndr(6, 24), rndr(16, 34), i & 1 ? pc('y') : CY_LED + 2);
    cam_xf = ((pl.x >> 4) - SW / 2) << 4, cam_yf = ((pl.y >> 4) - VH / 2) << 4;
}

/* ---- Dev ---- */
static void hurt(int dmg, int from_x) {
    if (pl.inv || pl.dead_t) return;
    if (game_demo && game_at_boss) return;   /* the boss demo: the bot gets to win */
    pl.hp -= dmg;
    pl.inv = 70, pl.hit_t = 3;
    shake = 6;
    pl.vx = (pl.x >> 4) < from_x ? -40 : 40;
    pl.vy = -60;
    if (pl.hp <= 0) {
        pl.hp = 0, pl.dead_t = 1, pl.dcause = next_cause, pl.duck = 0, pl.kneel = 0, pl.reload_t = 0;
        const int cx = (pl.x >> 4) + 5, cy = (pl.y >> 4) + 12;
        if (pl.dcause != D_MELT)   /* the shotgun flies out of his hands */
            spawn(PT_GUN, cx * SUB, (cy + 4) * SUB, pl.dir * rndr(14, 26), -rndr(50, 70), 400, 0);
        if (pl.dcause == D_HIT) {   /* knocked back, blood */
            pl.vy = -50, pl.vx = (pl.x >> 4) < from_x ? -22 : 22;
            if (from_x) pl.dir = (pl.x >> 4) < from_x ? 1 : -1;
            for (int i = 0; i < 30; i++)
                spawn(PT_BLOOD, cx * SUB, cy * SUB, -pl.dir * rndr(0, 40) + rndr(-16, 16), -rndr(10, 60), rndr(160, 260), i & 1 ? pc('r') : pc('R'));
            sfx(SFX_HURT, -1);
        } else pl.vx = pl.vy = 0;
        if (pl.dcause == D_MELT) sfx(SFX_SIZZLE, -1);
        if (pl.dcause == D_POOP) sfx(SFX_PLOP, -1);
        sfx(SFX_DIE, -1);
        if (fly_voice >= 0) sfx_stop(fly_voice), fly_voice = -1;
    } else sfx(SFX_HURT, -1);
    next_cause = D_HIT;
}

/* Dev's last moments, by what got him */
static void death_update(void) {
    const int t = ++pl.dead_t, cx = (pl.x >> 4) + 5;
    int y;
    switch (pl.dcause) {
        case D_MELT:   /* sinking, burning */
            if (t < 70) pl.y += 7;
            if (t % 3 == 0 && t < 90) {
                spawn(PT_SMOKE, (cx + rndr(-6, 6)) * SUB, (pl.surface - 2) * SUB, rndr(-4, 4), -rndr(6, 14), 40, pc(t < 40 ? 'W' : 'G'));
                spawn(PT_SPARK, (cx + rndr(-8, 8)) * SUB, pl.surface * SUB, rndr(-10, 10), -rndr(20, 40), 20, CY_MELT + rndr(0, 7));
            }
            break;
        case D_POOP:   /* covered first, then over he goes */
            if (t == 46) sfx(SFX_FART, -1), sfx(SFX_PLOP, -1);
            if (t < 50) {
                if (t % 6 == 0) spawn(PT_STINK, (cx + rndr(-8, 8)) * SUB, ((pl.y >> 4) + rndr(0, 24)) * SUB, rndr(-6, 6), -rndr(4, 10), 60, pc('l'));
                break;
            }
            /* fall through: toppling */
        default:   /* toppling over backwards, sliding to a stop */
            pl.vy += GRAV;
            if (pl.vy > MAXFALL) pl.vy = MAXFALL;
            y = pl.y;
            move_box(&pl.x, &y, 10, 28, pl.vx, 0, &pl.ground);
            if (move_box(&pl.x, &y, 10, 28, 0, pl.vy, &pl.ground) & 2) {
                if (pl.vy > 30 && t < 60) sfx_vol(SFX_LAND, -1, 80);
                pl.vy = 0, pl.vx = pl.vx * 3 / 4;
            }
            pl.y = y;
            break;
    }
}

static void fire(void) {
    const int cx = (pl.x >> 4) + 5, cy = (pl.y >> 4) + (pl.kneel ? 20 : pl.duck ? 21 : 7);
    if (pl.ammo <= 0) {
        sfx(SFX_EMPTY, -1);
        pl.reload_t = 1;   /* reload by itself */
        return;
    }
    pl.ammo--;
    pl.fire_t = 22, pl.recoil = 3, shake = 3;
    sfx(SFX_SHOT, -1);
    const float base = pl.aimup ? -0.785f : pl.duck ? 0.6f : pl.kneel ? 0.1f : 0.0f;   /* up, down, level (kneeling: along the floor) */
    for (int i = 0; i < 7; i++) {
        for (int k = 0; k < NPEL; k++)
            if (pel[k].life <= 0) {
                const float a = base + (i - 3) * 0.045f + (rndr(-10, 10) / 400.0f);
                const float sp = 8.5f + rndr(0, 10) / 10.0f;
                pel[k].x = (cx + pl.dir * (pl.aimup ? 11 : pl.duck ? 14 : pl.kneel ? 17 : 20)) * SUB;
                pel[k].y = (cy - (pl.aimup ? 14 : 0)) * SUB;
                pel[k].vx = (int)(cosf(a) * sp * SUB) * pl.dir, pel[k].vy = (int)(sinf(a) * sp * SUB);
                pel[k].life = 15 + rndr(0, 6);
                break;
            }
    }
    /* the shell flies out backwards, smoke at the muzzle */
    spawn(PT_SHELL, cx * SUB, (cy - 2) * SUB, -pl.dir * rndr(12, 24), -rndr(30, 45), 70, pc('r'));
    for (int i = 0; i < 5; i++)
        spawn(PT_SMOKE, (cx + pl.dir * (pl.aimup ? 14 : 22)) * SUB, (cy - (pl.aimup ? 16 : 1)) * SUB, pl.dir * rndr(2, 14),
              -rndr(2, 10), 24 + rndr(0, 12), R_CONC + 5);
}

static void player_update(void) {
    if (pl.dead_t) { death_update(); return; }
    /* aiming is done standing still: Up or Down held, Left and Right are
     * ignored (a hat pressed a little off straight up reports a diagonal) */
    const int aiming = in.up || in.down;
    const int walking = in.left != in.right && !aiming;
    pl.kneel = in.kneel && pl.ground;
    pl.duck = in.down && !in.up && !pl.kneel;   /* Down: the shotgun aimed down (pl.duck: aiming down) */
    pl.aimup = in.up;
    if (walking && !pl.kneel) {
        const int want = in.left ? -1 : 1;
        if (!pl.fire_t || pl.dir == want) pl.dir = want;
        const int against = (pl.vx > 0 && want < 0) || (pl.vx < 0 && want > 0);
        pl.vx += want * (against ? ACC_TURN : pl.ground ? ACC_GROUND : ACC_AIR);
        if (pl.vx > WALK) pl.vx = WALK;
        if (pl.vx < -WALK) pl.vx = -WALK;
    } else if (aiming && pl.ground) {
        pl.vx = 0;   /* aiming plants the feet: no slide */
    } else {
        const int fr = pl.ground ? DEC_GROUND : DEC_AIR;
        if (pl.vx > fr) pl.vx -= fr;
        else if (pl.vx < -fr) pl.vx += fr;
        else pl.vx = 0;
    }
    /* jumping: a few frames of grace both ways */
    if (PRESSED(jump)) pl.jbuf = 8;
    if (pl.jbuf) pl.jbuf--;
    if (pl.ground) pl.coyote = 7;
    else if (pl.coyote) pl.coyote--;
    if (pl.jbuf && pl.coyote) {
        pl.vy = -JUMPV, pl.jbuf = 0, pl.coyote = 0, pl.ground = 0;
        sfx_vol(SFX_JUMP, -1, 55);
        for (int i = 0; i < 4; i++) spawn(PT_SMOKE, ((pl.x >> 4) + 5) * SUB, ((pl.y >> 4) + 28) * SUB, rndr(-12, 12), -rndr(0, 4), 16, R_CONC + 4);
    }
    if (pl.vy < 0) pl.vy += !in.jump ? G_CUT : pl.vy > -18 ? G_HANG : G_UP;
    else pl.vy += in.jump && pl.vy < 14 && !pl.ground ? G_HANG : G_FALL;
    if (pl.vy > DEV_MAXFALL) pl.vy = DEV_MAXFALL;

    /* the shotgun: pumped after every shot, loaded a shell at a time */
    if (pl.fire_t) pl.fire_t--;
    if (pl.pump_t) pl.pump_t--;
    if (pl.recoil) pl.recoil--;
    if (pl.fire_t == 12 && pl.ammo > 0) sfx_vol(SFX_PUMP, -1, 70);
    if (PRESSED(fire) && !pl.fire_t) {
        if (pl.reload_t && pl.ammo > 0) pl.reload_t = 0;
        if (!pl.reload_t) fire();
    }
    if (PRESSED(reload) && pl.ammo < AMMO_MAX && !pl.reload_t) pl.reload_t = 1;
    if (pl.reload_t) {
        pl.reload_t++;
        if (pl.reload_t % 12 == 0) {
            pl.ammo++;
            sfx_vol(SFX_SHELL, -1, 70);
            if (pl.ammo >= AMMO_MAX) pl.reload_t = 0, pl.pump_t = 18, sfx_vol(SFX_PUMP, -1, 80);
        }
    }

    /* moving, and what is under the feet */
    const int h = pl.kneel ? 20 : 28, top_off = 28 - h;
    int y = pl.y + top_off * SUB;
    const int was_ground = pl.ground;
    const int fallv = pl.vy;
    int conv = 0;
    {
        const int k = solid_at((pl.x >> 4) + 5, (pl.y >> 4) + 29);
        if (pl.ground && k == 4) conv = -16;
        if (pl.ground && k == 5) conv = 16;
    }
    {   /* across; a ledge missed by a few pixels is stepped onto */
        const int ox = pl.x, oy = y;
        if (move_box(&pl.x, &y, 10, h, pl.vx + conv, 0, &pl.ground) & 1) {
            int ok = 0;
            for (int up = 1; up <= 6 && !ok && pl.vy >= -20; up++) {
                int tx = ox, ty = oy - up * SUB, g;
                if (blocks(tx >> 4, ty >> 4) || blocks((tx >> 4) + 9, ty >> 4)) break;   /* a ceiling */
                if (!(move_box(&tx, &ty, 10, h, pl.vx + conv, 0, &g) & 1)) pl.x = tx, y = ty, ok = 1;
            }
        }
    }
    if (pl.vy < 0) {   /* rising into a corner by a few pixels: slid past it */
        const int top = ((y + pl.vy) >> 4), l = pl.x >> 4, r_ = l + 9;
        const int hl = blocks(l, top), hr = blocks(r_, top);
        if (hl != hr)
            for (int k = 1; k <= 4; k++) {
                const int nl = hl ? l + k : l - k;
                if (!blocks(nl, top) && !blocks(nl + 9, top) && !blocks(nl, top + 8) && !blocks(nl + 9, top + 8)) {
                    pl.x = nl << 4;
                    break;
                }
            }
    }
    const int r = move_box(&pl.x, &y, 10, h, 0, pl.vy, &pl.ground);
    pl.y = y - top_off * SUB;
    if (r & 2) pl.vy = 0;
    if (r & 4) pl.vy = 1;
    if (pl.ground && !was_ground && fallv > 60) {
        sfx_vol(SFX_LAND, -1, 50);
        for (int i = 0; i < 5; i++) spawn(PT_SMOKE, ((pl.x >> 4) + 5) * SUB, ((pl.y >> 4) + 28) * SUB, rndr(-16, 16), -rndr(0, 6), 18, R_CONC + 4);
    }
    if (pl.x < 16 * SUB) pl.x = 16 * SUB;
    /* hazards: molten solder is the end; pin headers hurt and throw you up */
    for (int i = 0; i < 3; i++) {
        const int k = solid_at((pl.x >> 4) + 1 + i * 4, (pl.y >> 4) + 26);
        if (k == 3) {
            const int t = tile_at(((pl.x >> 4) + 1 + i * 4) >> 4, ((pl.y >> 4) + 26) >> 4);
            if (t == '^') {
                if (!pl.inv) hurt(1, (pl.x >> 4) + 5 - pl.dir);
                pl.vy = -90;
            } else {
                pl.surface = ((((pl.y >> 4) + 26) >> 4) << 4) + 3;
                pl.inv = 0, pl.hp = 1, next_cause = D_MELT, hurt(9, 0);
                burst(((pl.x >> 4) + 5) * SUB, pl.surface * SUB, 30, PT_BLOCK, CY_MELT, 8, 40, 30);
            }
            break;
        }
    }
    if ((pl.y >> 4) > map_h * 16 + 40) pl.inv = 0, pl.hp = 1, hurt(9, 0);
    if (pl.inv) pl.inv--;
    if (pl.hit_t) pl.hit_t--;
    if (pl.ground && walking && !pl.kneel) pl.anim++;
    else if (!walking) pl.anim = 0;
}

/* ---- the pellets ---- */
static void ent_hit(ent_t *e, int dmg, int dir);
static void pellets_update(void) {
    for (int k = 0; k < NPEL; k++) {
        pellet_t *p = &pel[k];
        if (p->life <= 0) continue;
        p->life--;
        for (int s = 0; s < 3 && p->life > 0; s++) {
            p->x += p->vx / 3, p->y += p->vy / 3;
            const int px = p->x >> 4, py = p->y >> 4;
            if (blocks(px, py)) {
                for (int i = 0; i < 3; i++) spawn(PT_SPARK, p->x, p->y, -p->vx / 6 + rndr(-12, 12), rndr(-20, 8), 10, pc('y'));
                if (rndr(0, 6) == 0) sfx_vol(SFX_RICO, px, 30);
                p->life = 0;
                break;
            }
            for (int i = 0; i < NENT; i++) {
                ent_t *e = &ent[i];
                if (e->kind < E_ZOMBIE || e->kind > E_BLOB || e->hp <= 0) continue;
                const int lift = e->kind == E_CHIP ? 6 : 0;   /* a low thing: a pellet just over it counts */
                if (overlap(px, py, 1, 1, e->x >> 4, (e->y >> 4) - lift, e->w, e->h + lift)) {
                    ent_hit(e, 1, p->vx > 0 ? 1 : -1);
                    p->life = 0;
                    break;
                }
            }
        }
    }
}

/* ---- the enemies ---- */
static int on_screen(int x, int y) {
    const int sx = x - (cam_xf >> 4), sy = y - cam_y;
    return sx > -48 && sx < SW + 48 && sy > -48 && sy < VH + 48;
}
static void ent_die(ent_t *e) {
    const int cx = (e->x >> 4) + e->w / 2, cy = (e->y >> 4) + e->h / 2;
    e->hp = 0;
    e->state = 9, e->t = 0;
    kills++;
    if (e->kind == E_ZOMBIE || e->kind == E_FAN) {
        sfx(SFX_ZDIE, cx);
        sfx(SFX_SPLAT, cx);
        const int f = e->dir < 0, sp = e->kind == E_ZOMBIE ? SP_ZOM_WALK1 : SP_FAN_WALK1;
        dissolve(&spr[sp][f], (e->x >> 4) + (f ? -9 : -8), (e->y >> 4) - 8, e->dir < 0 ? 1 : -1);
        add_score(e->kind == E_ZOMBIE ? 500 : 750, cx, cy - 20);
        e->kind = E_NONE;
    } else if (e->kind == E_DRONE || e->kind == E_CHIP) {
        sfx(SFX_CRUNCH, cx);
        const int f = e->dir < 0;
        dissolve(&spr[e->kind == E_DRONE ? SP_DRONE1 : SP_CHIP1][f], (e->x >> 4) - (e->kind == E_DRONE ? 4 : 2), (e->y >> 4) - (e->kind == E_DRONE ? 4 : 4), 0);
        burst(cx * SUB, cy * SUB, 14, PT_SPARK, pc('y'), 1, 40, 20);
        add_score(e->kind == E_DRONE ? 600 : 300, cx, cy - 16);
        e->kind = E_NONE;
    } else if (e->kind == E_SUPER) {
        sfx(SFX_ZDIE, cx), sfx(SFX_ROAR, cx), sfx(SFX_SPLAT, cx);
        shake = 14, flash_t = 6;
        const int f = e->dir < 0;
        dissolve(&spr[SP_SUPER1][f], (e->x >> 4) + (f ? -12 : -10), (e->y >> 4) - 10, e->dir < 0 ? 1 : -1);
        for (int i = 0; i < 30; i++)
            spawn(PT_BLOOD, cx * SUB, cy * SUB, rndr(-50, 50), -rndr(20, 80), rndr(200, 300), i & 1 ? pc('r') : pc('R'));
        add_score(3000, cx, cy - 30);
        popup(cx, cy - 44, "SUPERFAN CURED!", pc('y'));
        ent_t *d = new_ent(E_ITEM, 0, 0);
        if (d) d->item = SP_COFFEE, d->w = 14, d->h = 14, d->x = (cx - 7) * SUB, d->y = (cy - 20) * SUB, d->vy = -40, d->state = 1;
        e->kind = E_NONE;
    } else if (e->kind == E_BOSS) {   /* a long death: see enemies_update */
        kills--;
        e->state = 9, e->t = 0, e->vx = 0;
        sfx(SFX_ROAR, cx);
        return;
    } else if (e->kind == E_ZOPA) {
        sfx(SFX_CRUNCH, cx);
        sfx(SFX_FART, cx);
        shake = 10, flash_t = 5;
        burst(cx * SUB, cy * SUB, 26, PT_BLOCK, pc('e'), 1, 50, 50);
        burst(cx * SUB, cy * SUB, 12, PT_BLOCK, pc('u'), 1, 50, 50);
        burst(cx * SUB, (cy - 8) * SUB, 30, PT_BLOCK, pc('x'), 1, 45, 60);
        burst(cx * SUB, (cy - 8) * SUB, 10, PT_BLOCK, pc('q'), 1, 45, 60);
        for (int i = 0; i < 14; i++) spawn(PT_STINK, (cx + rndr(-12, 12)) * SUB, (cy - 4) * SUB, rndr(-6, 6), -rndr(6, 14), 80, pc('l'));
        add_score(1000, cx, cy - 24);
        /* the board leaves a part behind */
        ent_t *d = new_ent(E_ITEM, 0, 0);
        if (d) {
            static const int drop[4] = {SP_DIP, SP_XTAL, SP_LED, SP_CAP};
            d->item = drop[rndr(0, 3)], d->w = 14, d->h = 14, d->x = (cx - 7) * SUB, d->y = (cy - 30) * SUB;
            d->vy = -30, d->state = 1;
            parts_total++;
        }
    } else {   /* a thrown board or a blob, shot down */
        burst(cx * SUB, cy * SUB, 10, PT_BLOCK, e->kind == E_BOARD ? pc('e') : pc('x'), 1, 30, 25);
        e->kind = E_NONE;
        sfx_vol(SFX_PLOP, cx, 60);
        add_score(50, cx, cy - 10);
    }
}
static void ent_hit(ent_t *e, int dmg, int dir) {
    const int cx = (e->x >> 4) + e->w / 2, cy = (e->y >> 4) + e->h / 2;
    e->hp -= dmg;
    e->flash = 3;
    if (e->kind == E_BOARD || e->kind == E_BLOB) { ent_die(e); return; }
    if (e->kind == E_BOSS) {
        burst(cx * SUB, (cy - 4) * SUB, 2, PT_SPARK, pc('y'), 1, 30, 14);
        if (rndr(0, 4) == 0) burst(cx * SUB, (cy - 20) * SUB, 3, PT_BLOCK, pc('x'), 1, 30, 30);
        if (rndr(0, 6) == 0) sfx_vol(SFX_PLOP, cx, 60);
    } else if (e->kind == E_ZOPA) {
        burst(cx * SUB, (cy - 6) * SUB, 3, PT_BLOCK, pc('x'), 1, 30, 30);
        if (rndr(0, 2) == 0) sfx_vol(SFX_PLOP, cx, 70);
    } else {
        burst(cx * SUB, (cy - 4) * SUB, 3, PT_BLOCK, e->kind == E_DRONE || e->kind == E_CHIP ? pc('y') : pc('r'), 1, 30, 25);
        e->vx += dir * (e->kind == E_SUPER ? 4 : 18);
        e->dir = -dir;   /* turns to the shooter */
        if (e->state < 2) e->state = 0;
        if (rndr(0, 3) == 0) sfx_vol(SFX_SPLAT, cx, 60);
        if (e->kind == E_SUPER && rndr(0, 5) == 0) sfx_vol(SFX_ROAR, cx, 50);
    }
    if (e->hp <= 0) ent_die(e);
}

static ent_t *throw_at(ent_t *e, int kind) {
    ent_t *b = new_ent(kind, 0, 0);
    if (!b) return NULL;
    const int ex = (e->x >> 4) + e->w / 2, ey = (e->y >> 4) + (kind == E_BLOB ? 0 : 4);
    const int px = (pl.x >> 4) + 5, py = (pl.y >> 4) + 12;
    int dx = px - ex;
    const int dir = dx < 0 ? -1 : 1;
    if (dx * dir < 30) dx = dir * 30;
    const float speed = kind == E_BLOB ? 2.2f : 3.4f, g = kind == E_BLOB ? 0.25f : 0.12f;
    float t = (float)(dx * dir) / speed, vy = ((float)(py - ey) - 0.5f * g * t * t) / t;
    if (vy < -5.5f) vy = -5.5f;
    if (vy > 1.5f) vy = 1.5f;
    b->w = kind == E_BLOB ? 6 : 10, b->h = kind == E_BLOB ? 6 : 8;
    b->x = (ex - b->w / 2) * SUB, b->y = ey * SUB;
    b->vx = (int)(dir * speed * SUB), b->vy = (int)(vy * SUB), b->dir = dir, b->hp = 1;
    b->cool = (int)(g * SUB);
    sfx_vol(kind == E_BLOB ? SFX_PLOP : SFX_THROW, ex, 70);
    return b;
}

/* the arena's gate: hazard-striped blocks while the King lives and the fight is on */
static void gate(int shut) {
    for (int i = 0; i < gate_n; i++) {
        map[gate_y[i]][gate_x] = (u8)(shut ? 'X' : ' ');
        if (shut && i % 3 == 0)
            for (int k = 0; k < 3; k++) spawn(PT_SMOKE, (gate_x * 16 + 8) * SUB, (gate_y[i] * 16 + 8) * SUB, rndr(-20, 20), rndr(-10, 10), 30, R_CONC + 5);
    }
}
static ent_t *spawn_chip(int x, int y, int dir) {
    ent_t *c = new_ent(E_CHIP, 0, 0);
    if (c) c->x = x * SUB, c->y = y * SUB, c->w = 12, c->h = 8, c->hp = 1, c->dir = dir, c->cool = 50, c->vy = -50, c->vx = dir * 30;
    return c;
}
static void boss_update(ent_t *e, int dx, int touching) {
    const int ex = (e->x >> 4) + e->w / 2, ey = (e->y >> 4) + e->h / 2;
    if (e->state == 9) {   /* blown apart, a bang at a time, then gone */
        e->t++;
        if (e->t % 6 == 0) {
            const int bx = (e->x >> 4) + rndr(0, e->w), by = (e->y >> 4) + rndr(0, e->h);
            burst(bx * SUB, by * SUB, 14, PT_SPARK, pc('y'), 2, 50, 20);
            burst(bx * SUB, by * SUB, 6, PT_BLOCK, e->t & 8 ? pc('e') : pc('x'), 1, 40, 40);
            for (int k = 0; k < 3; k++) spawn(PT_SMOKE, bx * SUB, by * SUB, rndr(-20, 20), -rndr(5, 20), 40, R_CONC + 6);
            sfx_vol(e->t % 12 ? SFX_CRUNCH : SFX_SHOT, bx, 80);
            shake = 6, flash_t = 2;
        }
        e->flash = (e->t & 4) ? 2 : 0;
        if (e->t == 130) {
            const int f = e->dir < 0;
            dissolve(&spr[SP_KING1][f], e->x >> 4, (e->y >> 4) - 4, 0);
            for (int i = 0; i < 40; i++)
                spawn(PT_BLOOD, ex * SUB, (ey - 10) * SUB, rndr(-60, 60), -rndr(30, 90), rndr(220, 320), i & 1 ? pc('x') : pc('X'));
            sfx(SFX_FART, ex), sfx(SFX_CRUNCH, ex), sfx(SFX_WIN, -1);
            shake = 20, flash_t = 8;
            kills++;
            score_ += 10000;
            popup(cam_x + SW / 2, ey - 50, "THE Z0PA KING IS NO MORE!", pc('y'));
            popup(cam_x + SW / 2, ey - 38, "+10000", pc('y'));
            e->kind = E_NONE, boss = NULL, boss_dead = 1, boss_active = 0;
            gate(0);
        }
        return;
    }
    if (!boss_active) return;
    if (boss_intro) { boss_intro--; return; }
    e->t++;
    if (e->anim) e->anim--;
    const int phase = e->hp > BOSS_HP * 60 / 100 ? 1 : e->hp > BOSS_HP / 4 ? 2 : 3;
    const int left = (gate_x + 1) * 16 + 4, right = (map_w - 1) * 16 - e->w - 4;
    switch (e->state) {
        case 0: {   /* rolling to and fro */
            const int speed = phase == 1 ? 12 : phase == 2 ? 20 : 26;
            if ((e->x >> 4) <= left) e->dir = 1;
            if ((e->x >> 4) >= right) e->dir = -1;
            e->vx = e->dir * speed;
            if (--e->cool <= 0) {
                e->t = 0;
                e->state = phase == 3 && rndr(0, 1) ? 3 : 1;
                if (e->state == 3) sfx(SFX_ROAR, ex);
            }
            if (phase >= 2 && --e->item <= 0) {   /* hatches fake chips */
                int alive = 0;
                for (int i = 0; i < NENT; i++) alive += ent[i].kind == E_CHIP;
                if (alive < 4) {
                    spawn_chip(e->x >> 4, (e->y >> 4) + e->h - 10, -1);
                    spawn_chip((e->x >> 4) + e->w - 12, (e->y >> 4) + e->h - 10, 1);
                    sfx_vol(SFX_CHIRP, ex, 90), e->anim = 16;
                }
                e->item = phase == 3 ? 240 : 360;
            }
            break;
        }
        case 1: {   /* a volley of blobs */
            e->vx = 0;
            const int shots = phase == 1 ? 3 : 5;
            if (e->t % 12 == 10 && e->t / 12 < shots) {
                ent_t *b = throw_at(e, E_BLOB);
                if (b) b->vx += rndr(-10, 10), b->vy -= rndr(0, 20), b->y -= 30 * SUB;
                e->anim = 10;
            }
            if (e->t > shots * 12 + 20) e->state = 0, e->cool = phase == 1 ? 150 : 110;
            break;
        }
        case 3:   /* rumbling, about to charge */
            e->vx = 0, shake = 2;
            if (e->t == 40) e->state = 4, e->dir = dx < 0 ? -1 : 1, e->t = 0;
            break;
        case 4:   /* the charge, into the wall: the ceiling rains boards */
            e->vx = e->dir * 64;
            if ((e->x >> 4) <= left || (e->x >> 4) >= right) {
                e->state = 0, e->cool = 120, e->dir = -e->dir;
                shake = 16, sfx(SFX_STOMP, ex);
                for (int k = 0; k < 6; k++) {
                    ent_t *b = new_ent(E_BOARD, 0, 0);
                    if (!b) break;
                    b->w = 10, b->h = 8, b->hp = 1, b->dir = 1, b->cool = 3;
                    b->x = (left + rndr(0, right - left + e->w)) * SUB, b->y = (cam_y + 4 - k * 18) * SUB, b->vy = 8;
                }
            }
            break;
    }
    e->x += e->vx;
    if ((e->x >> 4) < left) e->x = left * SUB;
    if ((e->x >> 4) > right) e->x = right * SUB;
    if (touching) hurt(1, ex);
}

static void enemies_update(void) {
    int near_zopa = 100000, near_x = 0;
    const int pcx = (pl.x >> 4) + 5, pcy = (pl.y >> 4) + 14;
    for (int i = 0; i < NENT; i++) {
        ent_t *e = &ent[i];
        if (e->kind == E_NONE) continue;
        if (e->flash) e->flash--;
        const int ex = (e->x >> 4) + e->w / 2, ey = (e->y >> 4) + e->h / 2;
        const int dx = pcx - ex, dy = pcy - ey, adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
        const int touching = !pl.dead_t && overlap(pl.x >> 4, pl.y >> 4, 10, 28, e->x >> 4, e->y >> 4, e->w, e->h);
        switch (e->kind) {
            case E_ZOMBIE:
            case E_FAN: {
                if (e->state == 9) {   /* dead: falls, lies, then is gone */
                    e->t++;
                    e->vy += GRAV;
                    if (e->vx > 0) e->vx--;
                    if (e->vx < 0) e->vx++;
                    move_box(&e->x, &e->y, e->w, e->h, e->vx, e->vy, &e->ground);
                    if (e->ground) e->vy = 0;
                    if (e->t > 150) e->kind = E_NONE;
                    break;
                }
                const int awake = adx < 150 && ady < 48 && !pl.dead_t;
                e->t++;
                if (e->kind == E_ZOMBIE) {
                    if (e->state == 0) {
                        const int speed = awake ? 12 : 6;
                        if (awake) e->dir = dx < 0 ? -1 : 1;
                        e->vx = e->dir * speed + (e->vx - e->dir * speed) * 7 / 8;
                        if (awake && adx < 26 && ady < 24) e->state = 1, e->t = 0;
                        if (on_screen(ex, ey) && rndr(0, 260) == 0) sfx_vol(SFX_GROAN, ex, 55);
                    } else if (e->state == 1) {   /* winding up */
                        e->vx = 0;
                        if (e->t > 16) e->state = 2, e->t = 0, e->vx = e->dir * 28, sfx_vol(SFX_GROAN, ex, 70);
                    } else if (e->state == 2) {   /* the swipe */
                        if (e->t > 14) e->state = 0, e->t = 0;
                        if (touching) hurt(1, ex);
                    }
                } else {   /* the thrower keeps near home and throws */
                    if (e->state == 0) {
                        if (awake || (adx < 220 && ady < 100 && !pl.dead_t)) {
                            e->dir = dx < 0 ? -1 : 1;
                            e->vx = 0;
                            if (--e->cool <= 0 && adx < 230) e->state = 1, e->t = 0;
                        } else {
                            if ((e->x - e->home) > 40 * SUB) e->dir = -1;
                            if ((e->x - e->home) < -40 * SUB) e->dir = 1;
                            e->vx = e->dir * 5;
                        }
                    } else if (e->state == 1) {
                        e->vx = 0;
                        if (e->t == 14) throw_at(e, E_BOARD);
                        if (e->t > 28) e->state = 0, e->cool = rndr(70, 130);
                    }
                }
                e->vy += GRAV;
                if (e->vy > MAXFALL) e->vy = MAXFALL;
                /* turn at walls and edges */
                const int r = move_box(&e->x, &e->y, e->w, e->h, e->vx, e->vy, &e->ground);
                if (e->ground) e->vy = 0;
                if ((r & 1) && e->state == 0) {   /* a zombie climbs a step; else it turns */
                    const int fx = e->dir > 0 ? (e->x >> 4) + e->w + 1 : (e->x >> 4) - 2;
                    if (e->kind == E_ZOMBIE && e->ground && !blocks(fx, (e->y >> 4) - 4) && !blocks(fx, (e->y >> 4) + 4))
                        e->vy = -78;
                    else e->dir = -e->dir, e->vx = 0;
                }
                if (e->ground && e->state == 0) {
                    const int fx = e->dir > 0 ? (e->x >> 4) + e->w + 2 : (e->x >> 4) - 3, fy = (e->y >> 4) + e->h + 4;
                    const int k = solid_at(fx, fy);
                    if (!(k == 1 || k == 2 || k == 4 || k == 5)) e->dir = -e->dir, e->vx = 0;
                }
                if (touching && e->state != 2) hurt(1, ex);
                e->anim += e->vx < 0 ? -e->vx : e->vx;
                break;
            }
            case E_DRONE: {   /* hovers, shadows Dev from above, dives */
                e->t++, e->anim++;
                int tx = e->home + (int)(sinf(e->t * 0.03f) * 30) * SUB, ty = e->item + (int)(sinf(e->t * 0.05f) * 6) * SUB;
                const int near = adx < 180 && ady < 130 && !pl.dead_t;
                if (near) tx = (pcx - e->w / 2) * SUB, ty = (pcy - 60) * SUB, e->dir = dx < 0 ? -1 : 1;
                if (e->state == 0) {
                    int vx = (tx - e->x) / 24, vy = (ty - e->y) / 24;
                    vx = vx > 20 ? 20 : vx < -20 ? -20 : vx, vy = vy > 16 ? 16 : vy < -16 ? -16 : vy;
                    e->vx = (e->vx * 3 + vx) / 4, e->vy = (e->vy * 3 + vy) / 4;
                    if (near && --e->cool <= 0 && adx < 90) {
                        e->state = 1, e->t = 0, sfx_vol(SFX_DIVE, ex, 80);
                        const int d = adx + ady + 1;
                        e->vx = dx * 52 / d, e->vy = (dy + 6) * 52 / d;
                    }
                } else if (e->state == 1) {   /* the dive, then back up */
                    if (e->t > 34 || (e->y >> 4) > pcy + 10 || blocks(ex, ey + 6)) e->state = 0, e->cool = rndr(100, 170), e->vy = -24;
                }
                e->x += e->vx, e->y += e->vy;
                if (touching) hurt(1, ex);
                break;
            }
            case E_CHIP: {   /* scuttles, turns at edges, hops at Dev */
                e->anim += 3;
                if (e->ground) {
                    e->vx = e->dir * 22;
                    if (--e->cool <= 0 && adx < 80 && ady < 30 && !pl.dead_t) {
                        e->dir = dx < 0 ? -1 : 1, e->vx = e->dir * 34, e->vy = -64, e->cool = rndr(50, 90);
                        sfx_vol(SFX_CHIRP, ex, 70);
                    }
                }
                e->vy += GRAV;
                if (e->vy > MAXFALL) e->vy = MAXFALL;
                const int r = move_box(&e->x, &e->y, e->w, e->h, e->vx, e->vy, &e->ground);
                if (e->ground) e->vy = 0;
                if (r & 1) e->dir = -e->dir;
                if (e->ground) {
                    const int fx = e->dir > 0 ? (e->x >> 4) + e->w + 2 : (e->x >> 4) - 3;
                    const int k = solid_at(fx, (e->y >> 4) + e->h + 4);
                    if (!(k == 1 || k == 2 || k == 4 || k == 5)) e->dir = -e->dir;
                }
                if (touching) hurt(1, ex);
                break;
            }
            case E_SUPER: {   /* walks at Dev, throws three boards, slams the floor */
                e->t++;
                const int awake = adx < 230 && ady < 90 && !pl.dead_t;
                if (e->state == 0) {
                    if (awake) e->dir = dx < 0 ? -1 : 1;
                    e->vx = awake ? e->dir * 7 : 0;
                    e->anim += 7;
                    if (awake && adx < 44 && ady < 40) e->state = 2, e->t = 0, sfx_vol(SFX_ROAR, ex, 90);
                    else if (awake && --e->cool <= 0 && adx > 60) e->state = 1, e->t = 0;
                    if (awake && rndr(0, 300) == 0) sfx_vol(SFX_ROAR, ex, 60);
                } else if (e->state == 1) {   /* three boards, fanned */
                    e->vx = 0;
                    if (e->t == 18)
                        for (int k = -1; k <= 1; k++) {
                            ent_t *b = throw_at(e, E_BOARD);
                            if (b) b->vy += k * 18, b->vx += k * 6;
                        }
                    if (e->t > 40) e->state = 0, e->cool = rndr(110, 160);
                } else if (e->state == 2) {   /* arms up, then down on the floor */
                    e->vx = 0;
                    if (e->t == 26) {
                        shake = 12, sfx(SFX_STOMP, ex);
                        for (int i = 0; i < 16; i++)
                            spawn(PT_SMOKE, (ex + rndr(-24, 24)) * SUB, ((e->y >> 4) + e->h) * SUB, rndr(-30, 30), -rndr(2, 10), 26, R_CONC + 4);
                        if (adx < 56 && ady < 40 && pl.ground) hurt(1, ex), pl.vy = -70;
                    }
                    if (e->t > 46) e->state = 0, e->cool = rndr(60, 100);
                }
                e->vy += GRAV;
                if (e->vy > MAXFALL) e->vy = MAXFALL;
                move_box(&e->x, &e->y, e->w, e->h, e->vx, e->vy, &e->ground);
                if (e->ground) e->vy = 0;
                if (touching) hurt(1, ex);
                break;
            }
            case E_BOSS:
                boss_update(e, dx, touching && e->state != 9);
                break;
            case E_ZOPA: {
                if (e->state == 9) break;
                e->t++;
                if (adx < near_zopa && on_screen(ex, ey)) near_zopa = adx, near_x = ex;
                if (adx < 170 && ady < 100 && !pl.dead_t && --e->cool <= 0) {
                    throw_at(e, E_BLOB);
                    e->cool = rndr(110, 170), e->anim = 20;
                    for (int k = 0; k < 6; k++) spawn(PT_STINK, (ex + rndr(-8, 8)) * SUB, (ey - 10) * SUB, rndr(-6, 6), -rndr(4, 12), 50, pc('l'));
                }
                if (e->anim) e->anim--;
                if (e->t % 25 == 0) spawn(PT_STINK, (ex + rndr(-6, 6)) * SUB, (ey - 14) * SUB, rndr(-3, 3), -rndr(4, 8), 60, pc('l'));
                if (touching) next_cause = D_POOP, hurt(1, ex);
                break;
            }
            case E_BOARD:
            case E_BLOB: {
                e->vy += e->cool;
                e->x += e->vx, e->y += e->vy;
                e->anim++;
                const int bx = (e->x >> 4) + e->w / 2, by = (e->y >> 4) + e->h / 2;
                if (touching) {
                    if (e->kind == E_BLOB) next_cause = D_POOP;
                    hurt(1, bx - e->dir * 8);
                    if (e->kind == E_BLOB) burst(bx * SUB, by * SUB, 14, PT_BLOCK, pc('x'), 1, 30, 30);
                    e->kind = E_NONE;
                } else if (blocks(bx, by) || by > map_h * 16) {
                    burst(bx * SUB, by * SUB, 8, PT_BLOCK, e->kind == E_BOARD ? pc('e') : pc('x'), 1, 25, 25);
                    if (e->kind == E_BLOB) sfx_vol(SFX_SPLAT, bx, 40);
                    e->kind = E_NONE;
                }
                break;
            }
            case E_ITEM: {
                e->t++;
                if (e->state == 1) {   /* dropped: falls to the floor */
                    e->vy += GRAV / 2;
                    move_box(&e->x, &e->y, e->w, e->h, 0, e->vy, &e->ground);
                    if (e->ground) e->state = 0, e->vy = 0;
                }
                if (e->t % 40 == 0) spawn(PT_SPARK, (ex + rndr(-6, 6)) * SUB, (ey + rndr(-6, 6)) * SUB, 0, -4, 14, CY_LED + 2);
                if (touching) {
                    const int sp = e->item;
                    e->kind = E_NONE;
                    burst(ex * SUB, ey * SUB, 12, PT_SPARK, pc('y'), 1, 24, 16);
                    if (sp == SP_COFFEE) {
                        sfx(SFX_COFFEE, -1);
                        if (pl.hp < HP_MAX) pl.hp++;
                        popup(ex, ey - 12, "COFFEE!", pc('w'));
                        add_score(100, ex, ey - 24);
                        break;
                    }
                    parts_got++;
                    int key = 0;
                    for (int k = 0; k < 3; k++)
                        if (L->need[k] == sp) have[k] = 1, key = 1;
                    if (key) {
                        sfx(SFX_KEYITEM, -1);
                        popup(ex, ey - 12, sp == SP_RP2350 ? "RP2350!" : sp == SP_PSRAM ? "PSRAM!" : sp == SP_HDMI ? "HDMI!" : "PCB!", pc('y'));
                        score_ += 2000;
                        burst(ex * SUB, ey * SUB, 30, PT_SPARK, pc('w'), 1, 40, 30);
                    } else sfx(SFX_PICK, -1), add_score(item_score(sp), ex, ey - 12);
                }
                break;
            }
            case E_DOOR: {
                int all = 1;
                for (int k = 0; k < 3; k++)
                    if (L->need[k] >= 0 && !have[k]) all = 0;
                if (boss) all = 0;   /* the King first */
                if (all && !door_open) door_open = 1, sfx(SFX_DOOR, ex), popup(pcx, pcy - 30, "EXIT OPEN!", pc('l'));
                if (door_open && door_anim < 32) door_anim++;
                if (door_open && door_anim >= 32 && touching && !won) won = 1, sfx(SFX_WIN, -1);
                if (!door_open && touching && e->t++ % 90 == 0) popup(ex + 8, (e->y >> 4) - 8, "LOCKED", pc('r'));
                break;
            }
            case E_FLAG:
                if (!e->state && touching) {
                    e->state = 1;
                    pl.check_x = e->x + 4 * SUB, pl.check_y = e->y + 12 * SUB;
                    sfx(SFX_CHECK, ex);
                    popup(ex, ey - 30, "CHECKPOINT", pc('w'));
                    if (pl.ammo < AMMO_MAX) pl.reload_t = 1;
                }
                break;
        }
    }
    /* the flies' buzz follows the nearest board */
    if (near_zopa < 100000 && !pl.dead_t) {
        int vol = 60 - near_zopa / 4;
        if (vol < 8) vol = 8;
        int pan = (near_x - (cam_xf >> 4) - SW / 2) * 100 / 200;
        pan = pan < -80 ? -80 : pan > 80 ? 80 : pan;
        if (fly_voice < 0) fly_voice = sfx_loop(SFX_BUZZ, vol, pan);
        else sfx_change(fly_voice, vol, pan);
    } else if (fly_voice >= 0) sfx_stop(fly_voice), fly_voice = -1;
}

/* molten solder in view bubbles and spits */
static void solder_bubbles(void) {
    if (frame % 3) return;
    const int tx = (cam_x >> 4) + rndr(0, SW / 16), ty0 = cam_y >> 4;
    for (int ty = ty0; ty <= ty0 + VH / 16; ty++)
        if ((tile_at(tx, ty) & 127) == '~') {
            const int x = tx * 16 + rndr(1, 14), y = ty * 16 + 3;
            spawn(PT_SPARK, x * SUB, y * SUB, rndr(-4, 4), -rndr(10, 26), rndr(14, 30), CY_MELT + rndr(0, 7));
            if (rndr(0, 3) == 0) spawn(PT_SMOKE, x * SUB, (y - 2) * SUB, rndr(-2, 2), -rndr(4, 8), 30, R_GLOW + 6);
            break;
        }
}
static void particles_update(void) {
    solder_bubbles();
    for (int i = 0; i < NPART; i++) {
        part_t *p = &part[i];
        if (p->life <= 0) continue;
        p->life--;
        switch (p->kind) {
            case PT_SMOKE:
            case PT_STINK:
                p->x += p->vx, p->y += p->vy;
                p->vx = p->vx * 15 / 16;
                if (p->kind == PT_STINK) p->x += (int)(sinf((p->life + i) * 0.15f) * 6);
                break;
            case PT_SHELL:
                p->vy += 4;
                p->x += p->vx, p->y += p->vy;
                if (blocks(p->x >> 4, p->y >> 4) && p->vy > 0) {
                    p->y -= p->vy, p->vy = -p->vy * 2 / 5, p->vx = p->vx * 2 / 3;
                    if (p->vy < -8 && p->life > 30) sfx_vol(SFX_SHELL, p->x >> 4, 15);
                }
                break;
            case PT_GUN:   /* spinning while it flies; c is its angle (degrees) */
                if (p->vx == 0 && p->vy == 0) break;
                p->vy += 5;
                p->x += p->vx, p->y += p->vy, p->c += p->vx > 0 ? 25 : -25;
                if (blocks(p->x >> 4, (p->y >> 4) + 1)) {
                    p->y -= p->vy;
                    if (p->vy < 14) p->vx = p->vy = 0, p->c = 0, sfx_vol(SFX_SHELL, p->x >> 4, 60);
                    else p->vy = -p->vy / 3, p->vx /= 2, sfx_vol(SFX_EMPTY, p->x >> 4, 80);
                }
                break;
            case PT_PIX:
            case PT_BLOOD:   /* fall, and lie where they land */
                if (p->vx == 0 && p->vy == 0) break;
                p->vy += 4;
                p->x += p->vx, p->y += p->vy;
                if (blocks(p->x >> 4, p->y >> 4) || (p->vy > 0 && solid_at(p->x >> 4, p->y >> 4) == 2)) {
                    p->y -= p->vy;
                    if (p->vy < 12) p->vx = p->vy = 0;
                    else p->vy = -p->vy / 4, p->vx /= 3;
                }
                break;
            default:
                p->vy += p->kind == PT_SPARK ? 1 : 4;
                p->x += p->vx, p->y += p->vy;
                if (p->kind == PT_BLOCK && blocks(p->x >> 4, p->y >> 4)) {
                    p->y -= p->vy, p->vy = -p->vy / 3, p->vx /= 2;
                }
        }
    }
    for (int i = 0; i < NPOP; i++)
        if (pop[i].t > 0) pop[i].t--, pop[i].y -= pop[i].t > 25;
}

/* ---- the camera ---- */
static void camera_update(int snap) {
    const int want_look = pl.dir * 36;
    look += (want_look - look) / 12;
    /* up and down, the camera keeps still through a jump: it follows where Dev
     * stands, or when he leaves a window round the middle */
    static int ground_y;
    const int py = (pl.y >> 4) + 14;
    if (pl.ground || snap || pl.dead_t) ground_y = py;
    if (py < ground_y - 56) ground_y = py + 56;
    if (py > ground_y + 24) ground_y = py - 24;
    int tx = (pl.x >> 4) + 5 - SW / 2 + look, ty = ground_y - VH / 2 - 8;
    const int maxx = map_w * 16 - SW, maxy = map_h * 16 - VH;
    tx = tx < 0 ? 0 : tx > maxx ? maxx : tx;
    if (boss_active && tx < (gate_x + 1) * 16 - 8) tx = (gate_x + 1) * 16 - 8;   /* the arena holds the camera */
    ty = ty < 0 ? 0 : ty > maxy ? maxy : ty;
    if (snap) cam_xf = tx << 4, cam_yf = ty << 4;
    cam_xf += ((tx << 4) - cam_xf) / 6;
    cam_yf += ((ty << 4) - cam_yf) / 8;
    cam_y = cam_yf >> 4;
    cam_x = cam_xf >> 4;
}

/* ---- drawing ---- */
/* Dev dying: toppled (his own picture turned), sunk, or covered */
static void draw_death(int cx, int cy) {
    const int t = pl.dead_t, f = pl.dir < 0;
    const int mx = (pl.x >> 4) + 5 - cx, feet = (pl.y >> 4) + 28 - cy;
    const int sx = (pl.x >> 4) - cx - (f ? DEV_W - 19 : 8), sy = (pl.y >> 4) - cy - 8;
    if (t > DEATH_FRAMES - 30 && (t & 4)) return;   /* blinking out */
    if (pl.dcause == D_MELT) {   /* drawn down to the solder's top; charred as he goes */
        const int above = pl.surface - cy - sy;
        const img_t *im = &spr[t > 24 ? SP_DEV_CHAR : SP_DEV_STAND][f];
        if (t < 3) im = &spr_white[SP_DEV_STAND][f];
        if (above > 0) img_draw_rows(im, sx + (t < 60 ? (t & 2) - 1 : 0), sy, 0, above);
        if (t > 72) {   /* his cap, left floating */
            const int bob = (int)(sinf(t * 0.12f) * 1.5f);
            img_draw(&spr[SP_DEV_CAP][f], mx - 9, pl.surface - cy - 6 + bob);
        }
        return;
    }
    int k = 0, poop = pl.dcause == D_POOP;
    if (poop && t < 50) {   /* the brown climbs him from the feet */
        const int line = 36 - t * 36 / 44;
        img_draw_rows(&spr[SP_DEV_STAND][f], sx, sy, 0, line > 0 ? line : 0);
        if (line < 36) img_draw_rows(&spr[SP_DEV_POOP][f], sx, sy + (line > 0 ? line : 0), line > 0 ? line : 0, 36);
        return;
    }
    const int t0 = poop ? 50 : 6;
    k = t < t0 ? 0 : (t - t0) / 5;
    if (k > 6) k = 6;
    const int base = poop ? SP_DEV_PROT0 : SP_DEV_ROT0;
    const img_t *im = !poop && t < 3 ? &spr_white[base][f] : &spr[base + k][f];
    img_draw(im, mx - 22, feet - rot_bottom[k] - 1);
}

static void draw_world(void) {
    const int sx = shake ? rndr(-shake, shake) / 2 : 0, sy = shake ? rndr(-shake, shake) / 2 : 0;
    const int cx = cam_x + sx, cy = cam_y + sy;
    /* the far wall, then the pillars nearer, each scrolled at its own pace */
    const int maxy = map_h * 16 - VH;
    int by = maxy > 0 ? cy * (256 - VH) / maxy : 0;
    by = by < 0 ? 0 : by > 256 - VH ? 256 - VH : by;
    /* rows of solid tiles right across hide the wall: not drawn */
    memset(backdrop_hidden, 0, sizeof backdrop_hidden);
    for (int ty = cy >> 4; ty <= (cy >> 4) + VH / 16; ty++) {
        int all = 1;
        for (int tx = cx >> 4; tx <= (cx >> 4) + SW / 16 && all; tx++) all = tile_opaque[tile_at(tx, ty)];
        if (!all) continue;
        for (int y = ty * 16 - cy; y < ty * 16 - cy + 16; y++)
            if (y >= 0 && y < VH) backdrop_hidden[y] = 1;
    }
    backdrop_draw(cx / 4, by, cx / 2, VH);
    memset(backdrop_hidden, 0, sizeof backdrop_hidden);
    PROF(1);
    PROF(2);
    /* the tiles */
    const int tx0 = cx >> 4, ty0 = cy >> 4;
    for (int ty = ty0; ty <= ty0 + VH / 16 + 1; ty++) {
        const int py = ty * 16 - cy;
        if (py >= VH) break;
        for (int tx = tx0; tx <= tx0 + SW / 16 + 1; tx++) {
            const int t = tile_at(tx, ty);
            if (t == ' ' || !tile[t].px) continue;
            const int px = tx * 16 - cx;
            if (py + 16 > VH) {   /* the last row stops at the panel */
                fk_gfx_blit(px, py, 16, VH - py, tile[t].px, 16, tile_opaque[t] ? -1 : 0);
                continue;
            }
            fk_gfx_blit(px, py, 16, 16, tile[t].px, 16, tile_opaque[t] ? -1 : 0);
        }
    }
    PROF(3);
    /* the things */
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < NENT; i++) {
            ent_t *e = &ent[i];
            if (e->kind == E_NONE) continue;
            const int ex = (e->x >> 4) - cx, ey = (e->y >> 4) - cy;
            if (ex < -48 || ex > SW + 16 || ey < -64 || ey > VH + 16) continue;
            const int late = e->kind == E_BOARD || e->kind == E_BLOB || e->kind == E_ITEM;
            if (late != pass) continue;
            const int f = e->dir < 0;
            int sp = -1, ox = 0, oy = 0;
            switch (e->kind) {
                case E_ZOMBIE:
                    if (e->state == 9) sp = SP_ZOM_DEAD;
                    else if (e->state == 1) sp = SP_ZOM_ATK1;
                    else if (e->state == 2) sp = SP_ZOM_ATK2;
                    else sp = SP_ZOM_WALK1 + (e->anim / 90) % 4;
                    ox = f ? -9 : -8, oy = -8;
                    if (e->state == 9 && e->t > 110 && (e->t & 2)) sp = -1;
                    break;
                case E_FAN:
                    if (e->state == 9) sp = SP_FAN_DEAD;
                    else if (e->state == 1) sp = e->t < 14 ? SP_FAN_THROW1 : SP_FAN_THROW2;
                    else sp = SP_FAN_WALK1 + (e->anim / 60) % 4;
                    ox = f ? -9 : -8, oy = -8;
                    if (e->state == 9 && e->t > 110 && (e->t & 2)) sp = -1;
                    break;
                case E_ZOPA: {
                    static const int seq[4] = {SP_ZOPA, SP_ZOPA2, SP_ZOPA, SP_ZOPA3};
                    sp = e->state == 9 ? SP_ZOPA_DEAD : e->anim ? SP_ZOPA2 + (e->anim / 4) % 2 : seq[(e->t / 12) & 3];
                    ox = -1, oy = -4;
                    if (e->state != 9)   /* the flies */
                        for (int k = 0; k < 3; k++) {
                            const float a = (frame + k * 40) * (0.09f + k * 0.02f);
                            const int fx = ex + 15 + (int)(cosf(a) * (10 + k * 3)), fy = ey - 2 + (int)(sinf(a * 1.7f) * 6);
                            fk_gfx_fill(fx, fy, 2, 1, pc('k'));
                            fk_gfx_pixel(fx + (frame & 1), fy - 1, pc('W'));
                        }
                    break;
                }
                case E_DRONE: sp = SP_DRONE1 + ((e->anim >> 1) & 1), ox = -4, oy = -4; break;
                case E_CHIP: sp = SP_CHIP1 + ((e->anim >> 3) & 1), ox = -2, oy = -4; break;
                case E_SUPER:
                    if (e->state == 1) sp = SP_SUPER_ATK;
                    else if (e->state == 2) sp = e->t < 26 ? SP_SUPER_ATK : SP_SUPER_SLAM;
                    else sp = SP_SUPER1 + (e->anim / 90) % 4;
                    ox = f ? -12 : -10, oy = -10;
                    {   /* his health over his head */
                        const int bw = 30, fillw = bw * e->hp / SUPER_HP;
                        fk_gfx_fill(ex - 5, ey - 10, bw + 2, 4, pc('k'));
                        fk_gfx_fill(ex - 4, ey - 9, fillw, 2, e->hp > SUPER_HP / 3 ? pc('r') : CY_LED);
                    }
                    break;
                case E_BOSS: {
                    static const int seq[4] = {SP_KING1, SP_KING2, SP_KING1, SP_KING3};
                    sp = e->anim ? SP_KING2 + (e->anim / 3) % 2 : seq[(frame / 10) & 3];
                    ox = -4, oy = 0;
                    if (e->state == 3) ox += rndr(-1, 1);
                    /* the treads */
                    const int ty = ey + 54, tw = 58, tx0 = ex - 1;
                    fk_gfx_fill(tx0, ty, tw, 8, pc('k'));
                    fk_gfx_fill(tx0 + 1, ty + 1, tw - 2, 6, pc('D'));
                    const int roll = (e->x >> 5) & 3;
                    for (int k = 0; k < 6; k++) {
                        fk_gfx_disc(tx0 + 5 + k * 10, ty + 4, 3, pc('g'));
                        fk_gfx_pixel(tx0 + 5 + k * 10 + (roll & 1 ? 1 : -1), ty + 4 + (roll & 2 ? 1 : -1), pc('k'));
                    }
                    for (int k = roll; k < tw - 2; k += 4) fk_gfx_pixel(tx0 + 1 + k, ty, pc('G'));
                    if (e->state != 9)   /* a swarm of flies */
                        for (int k = 0; k < 6; k++) {
                            const float a = (frame + k * 30) * (0.07f + k * 0.015f);
                            const int fx = ex + 34 + (int)(cosf(a) * (18 + k * 3)), fy = ey + 14 + (int)(sinf(a * 1.6f) * 9);
                            fk_gfx_fill(fx, fy, 2, 1, pc('k'));
                            fk_gfx_pixel(fx + (frame & 1), fy - 1, pc('W'));
                        }
                    break;
                }
                case E_BOARD: sp = SP_BOARD1 + (e->anim / 3) % 4, ox = -2, oy = -3; break;
                case E_BLOB:
                    fk_gfx_disc(ex + 3, ey + 3, 3, pc('X'));
                    fk_gfx_disc(ex + 3, ey + 2, 2, pc('x'));
                    fk_gfx_pixel(ex + 2, ey + 1, pc('q'));
                    break;
                case E_ITEM: {
                    sp = e->item, ox = -1, oy = -1 + (int)(sinf((frame + e->t) * 0.08f) * 2);
                    const int key = e->item == SP_RP2350 || e->item == SP_PSRAM || e->item == SP_HDMI || e->item == SP_PCB;
                    if (key) {   /* a glow that breathes */
                        const int r = 9 + (int)(sinf(frame * 0.1f) * 2);
                        fk_gfx_circle(ex + 7, ey + 7 + oy, r, pc('y'));
                        fk_gfx_circle(ex + 7, ey + 7 + oy, r + 2, pc('Y'));
                    }
                    if (e->item == SP_COFFEE)
                        for (int k = 0; k < 3; k++) fk_gfx_pixel(ex + 5 + k * 2 + (int)(sinf(frame * 0.2f + k) * 1.5f), ey + 1 - ((frame / 6 + k * 2) % 6), pc('W'));
                    break;
                }
                case E_DOOR: {   /* a frame, two leaves that slide, a light, the sign */
                    const int open = door_anim / 2;
                    fk_gfx_fill(ex - 3, ey - 3, 38, 51, R_STEEL + 1);
                    fk_gfx_fill(ex - 3, ey - 3, 38, 1, R_STEEL + 5);
                    fk_gfx_fill(ex, ey, 32, 48, pc('k'));
                    if (door_open) fk_gfx_fill(ex + 2, ey + 2, 28, 46, R_GLOW + 3 + (frame / 8) % 2);
                    fk_gfx_fill(ex + 0, ey, 16 - open, 48, R_STEEL + 4);
                    fk_gfx_fill(ex + 16 + open, ey, 16 - open, 48, R_STEEL + 4);
                    if (16 - open > 1) {
                        fk_gfx_fill(ex + 15 - open, ey, 1, 48, R_STEEL + 1), fk_gfx_fill(ex + 16 + open, ey, 1, 48, R_STEEL + 6);
                        fk_gfx_fill(ex + 3, ey + 20, 10 - open > 0 ? 10 - open : 0, 3, R_STEEL + 2);
                    }
                    fk_gfx_fill(ex + 4, ey - 15, 24, 10, pc('k'));
                    text_draw(ex + 5, ey - 14, "EXIT", door_open ? CY_NEON : pc('R'), -1, 1);
                    fk_gfx_disc(ex + 34, ey + 18, 2, door_open ? pc('l') : CY_LED);
                    break;
                }
                case E_FLAG: sp = e->state ? SP_FLAG1 : SP_FLAG0, ox = 0, oy = 0; break;
            }
            if (sp >= 0) {
                const img_t *im = e->flash ? &spr_white[sp][f] : &spr[sp][f];
                img_draw(im, ex + ox, ey + oy);
            }
        }
    /* Dev */
    if (pl.dead_t) draw_death(cx, cy);
    else {
        int sp = SP_DEV_STAND;
        if (pl.kneel) sp = SP_DEV_KNEEL;
        else if (pl.duck) sp = SP_DEV_DUCK;
        else if (!pl.ground) sp = pl.vy < 0 ? SP_DEV_JUMP : SP_DEV_FALL;
        else if (pl.anim) sp = SP_DEV_WALK1 + (pl.anim / 6) % 4;
        /* loading: the gun canted up, a shell at a time from the belt into the
         * port, the gun nudged as each goes in; then the pump racked */
        const int loading = pl.reload_t && !pl.dead_t && !pl.duck && !pl.kneel && pl.ground;
        const int phase = pl.reload_t % 12;
        if (!pl.dead_t && !pl.duck && !pl.kneel) {
            if (loading) sp = SP_DEV_LOAD;
            else if (pl.aimup) sp = SP_DEV_UP;
            else if (pl.fire_t > 14) sp = SP_DEV_SHOOT;
            else if (pl.pump_t > 8 || pl.fire_t > 6) sp = SP_DEV_RELOAD;
        }
        const int f = pl.dir < 0;
        const int px = (pl.x >> 4) - cx - (f ? DEV_W - 19 : 8) - pl.dir * pl.recoil, py = (pl.y >> 4) - cy - 8 + (loading && phase >= 9);
        /* hit: a flash; then, while nothing can hurt him, half there and whole
         * by turns, quicker as it runs out */
        const int ghost = pl.inv && ((pl.inv / (pl.inv > 30 ? 8 : 4)) & 1);
        img_draw(pl.hit_t ? &spr_white[sp][f] : ghost ? &dev_ghost[sp][f][frame & 1] : &spr[sp][f], px, py);
        if (loading && phase < 9) {
            const int sx = 10 + (15 - 10) * phase / 8, sy = 26 - (26 - 19) * phase / 8 - (phase > 2 && phase < 7) * 2;
            img_draw(&spr[SP_SHELL_SMALL][0], f ? px + DEV_W - 1 - sx - 3 : px + sx, py + sy);
        }
        if (pl.fire_t > 17 && !pl.dead_t) {   /* the muzzle flash */
            /* at the muzzle: (33, 15) level, (25, 1) up, 7 lower ducking */
            if (pl.aimup) img_draw(&spr[SP_FLASH_UP][f], f ? px + DEV_W - 1 - 25 - 7 : px + 23, py - 6);
            else if (pl.duck) img_draw(&spr[SP_FLASH_DOWN][f], f ? px + DEV_W - 1 - 30 - 6 : px + 26, py + 24);
            else if (pl.kneel) img_draw(&spr[SP_FLASH][f], f ? px + DEV_W - 1 - 32 - 11 : px + 32, py + 22);
            else img_draw(&spr[SP_FLASH][f], f ? px + DEV_W - 1 - 33 - 11 : px + 33, py + 11);
        }
    }
    /* the pellets: short streaks */
    for (int k = 0; k < NPEL; k++)
        if (pel[k].life > 0) {
            const int x = (pel[k].x >> 4) - cx, y = (pel[k].y >> 4) - cy;
            fk_gfx_line(x, y, x - pel[k].vx / 40, y - pel[k].vy / 40, pc('a'));
        }
    /* particles */
    for (int i = 0; i < NPART; i++) {
        const part_t *p = &part[i];
        if (p->life <= 0) continue;
        const int x = (p->x >> 4) - cx, y = (p->y >> 4) - cy;
        if (x < -8 || x > SW + 8 || y < -8 || y >= VH) continue;
        switch (p->kind) {
            case PT_DOT:
            case PT_SPARK: fk_gfx_pixel(x, y, p->c); break;
            case PT_BLOCK: fk_gfx_fill(x, y, 2, 2, p->c); break;
            case PT_GUN: {   /* a stock and a barrel, turned */
                if (p->life < 30 && (p->life & 2)) break;
                const float a = p->c * 3.14159f / 180, ca = cosf(a), sa = sinf(a);
                fk_gfx_line(x - (int)(ca * 7), y - (int)(sa * 7), x, y, pc('n'));
                fk_gfx_line(x - (int)(ca * 7) + (int)(-sa), y - (int)(sa * 7) + (int)ca, x, y + 1, pc('N'));
                fk_gfx_line(x, y, x + (int)(ca * 9), y + (int)(sa * 9), pc('g'));
                fk_gfx_line(x + (int)(-sa), y + (int)ca, x + (int)(ca * 9) + (int)(-sa), y + (int)(sa * 9) + (int)ca, pc('G'));
                break;
            }
            case PT_PIX:
                if (p->life > 12 || (p->life & 2)) fk_gfx_pixel(x, y, p->c);
                break;
            case PT_BLOOD:
                if (p->life > 20 || (p->life & 2)) fk_gfx_fill(x, y, 2, p->vy || p->vx ? 2 : 1, p->c);
                break;
            case PT_SHELL: fk_gfx_fill(x, y, 3, 2, p->c), fk_gfx_pixel(x + (p->vx > 0 ? 0 : 2), y, pc('u')); break;
            case PT_SMOKE: {
                const int r = 1 + (p->max - p->life) / 6;
                fk_gfx_disc(x, y, r, p->life > p->max / 2 ? R_CONC + 6 : R_CONC + 4);
                break;
            }
            case PT_STINK: {
                const int r = 1 + (p->max - p->life) / 15;
                if (p->life > 8 || (p->life & 1)) fk_gfx_circle(x, y, r, p->life > p->max / 2 ? pc('l') : pc('Z'));
                break;
            }
        }
    }
    if (boss && (boss_active || boss->state == 9)) {   /* his name and his health, at the top */
        const int w = 200, x0 = (SW - w) / 2, fillw = (w - 4) * boss->hp / BOSS_HP;
        text_draw(x0, 6, "THE Z0PA KING", pc('y'), pc('k'), 1);
        fk_gfx_fill(x0, 16, w, 7, pc('k'));
        fk_gfx_rect(x0, 16, w, 7, pc('Y'));
        if (fillw > 0) fk_gfx_fill(x0 + 2, 18, fillw, 3, boss->hp > BOSS_HP / 4 ? pc('r') : CY_LED);
        if (boss_intro > 20) {
            const int y = 70 + (boss_intro > 100 ? (boss_intro - 100) * 6 : 0);
            fk_gfx_fill(0, y - 6, SW, 44, pc('k'));
            fk_gfx_fill(0, y - 6, SW, 1, pc('r')), fk_gfx_fill(0, y + 37, SW, 1, pc('r'));
            text_center(y, "THE Z0PA KING", pc('y'), pc('R'), 3);
            text_center(y + 26, "HIS MAJESTY WANTS YOUR PARTS", pc('w'), -1, 1);
        }
    }
    for (int i = 0; i < NPOP; i++)
        if (pop[i].t > 0 && (pop[i].t > 12 || (pop[i].t & 2))) {
            const int w = text_w(pop[i].s, 1);
            text_draw(pop[i].x - cx - w / 2, pop[i].y - cy, pop[i].s, pop[i].c, pc('k'), 1);
        }
}

/* the missing parts show as a dark shape: spr_white is white, so a dark copy */
static img_t shadow_of[SP_N];
static void make_shadows(void) {
    for (int k = SP_RES; k <= SP_COFFEE; k++)
        if (!shadow_of[k].px) shadow_of[k] = img_white(spr[k][0], R_HUD + 3);
}

static img_t hud_cache;
static int hud_sig[12];
static void draw_hud_now(void);
/* the panel: drawn again only when something on it changed, else its picture */
static void draw_hud(void) {
    PROF(4);
    int sig[12] = {score_, pl.hp, pl.ammo, lives_, have[0], have[1], have[2], door_open,
                   pl.reload_t ? 1 + ((frame & 8) != 0) : 0, pl.ammo == 0 ? 1 + ((frame & 16) != 0) : 0, level_, 0};
    if (!hud_cache.px) hud_cache = img_new(SW, SH - VH), hud_sig[11] = -1;
    if (memcmp(sig, hud_sig, sizeof sig)) {
        memcpy(hud_sig, sig, sizeof sig);
        draw_hud_now();
        memcpy(hud_cache.px, (u8 *)fk_gfx_buffer() + VH * SW, (size_t)(SW * (SH - VH)));
    } else fk_gfx_blit(0, VH, SW, SH - VH, hud_cache.px, SW, -1);
}
static void draw_hud_now(void) {
    const int y0 = VH;
    fk_gfx_fill(0, y0, SW, SH - VH, R_HUD + 1);
    fk_gfx_fill(0, y0, SW, 1, R_HUD + 6);
    fk_gfx_fill(0, y0 + 1, SW, 1, R_HUD + 4);
    fk_gfx_fill(0, SH - 1, SW, 1, R_HUD + 0);
    for (int x = 4; x < SW; x += 106) fk_gfx_fill(x, y0 + 5, 1, 1, R_HUD + 5), fk_gfx_fill(x, SH - 6, 1, 1, R_HUD + 5);
    /* Dev's face and the lives */
    fk_gfx_fill(6, y0 + 6, 22, 20, R_HUD + 0);
    img_draw(&spr[SP_FACE][0], 8, y0 + 8);
    char s[32];
    snprintf(s, sizeof s, "x%d", lives_);
    text_draw(31, y0 + 13, s, pc('w'), pc('k'), 1);
    /* health and shells */
    for (int i = 0; i < HP_MAX; i++) img_draw(&spr[i < pl.hp ? SP_HEART : SP_HEART0][0], 52 + i * 11, y0 + 6);
    for (int i = 0; i < AMMO_MAX; i++) {
        if (i < pl.ammo) img_draw(&spr[SP_SHELL][0], 52 + i * 6, y0 + 19);
        else fk_gfx_fill(53 + i * 6, y0 + 22, 2, 3, R_HUD + 0);
    }
    if (pl.reload_t && (frame & 8)) text_draw(52 + 8 * 6 + 2, y0 + 20, "R", pc('y'), -1, 1);
    else if (pl.ammo == 0 && (frame & 16)) text_draw(52 + 8 * 6 + 2, y0 + 20, "R!", pc('r'), -1, 1);
    /* the score */
    text_draw(130, y0 + 5, "SCORE", R_HUD + 5, -1, 1);
    snprintf(s, sizeof s, "%07d", score_);
    text_draw(114, y0 + 14, s, pc('y'), pc('k'), 2);
    /* the bill of materials: what the exit wants */
    text_draw(222, y0 + 5, "BOM", R_HUD + 5, -1, 1);
    int x = 222;
    for (int k = 0; k < 3; k++) {
        if (L->need[k] < 0) continue;
        fk_gfx_fill(x, y0 + 13, 18, 18, R_HUD + 0);
        fk_gfx_rect(x, y0 + 13, 18, 18, have[k] ? pc('y') : R_HUD + 3);
        img_draw(have[k] ? &spr[L->need[k]][0] : &shadow_of[L->need[k]], x + 1, y0 + 14);
        x += 21;
    }
    text_draw(272, y0 + 5, "EXIT", R_HUD + 5, -1, 1);
    fk_gfx_disc(283, y0 + 21, 5, pc('k'));
    fk_gfx_disc(283, y0 + 21, 4, door_open ? pc('l') : CY_LED);
}

static void draw_banner(void) {
    if (intro_t <= 0) return;
    const int t = 200 - intro_t;
    int y = 40;
    if (t < 20) y = 40 - (20 - t) * 4;
    if (intro_t < 20) y = 40 - (20 - intro_t) * 4;
    fk_gfx_fill(0, y - 6, SW, 58, pc('k'));
    fk_gfx_fill(0, y - 6, SW, 1, pc('y')), fk_gfx_fill(0, y + 51, SW, 1, pc('y'));
    text_center(y, L->name, pc('w'), -1, 1);
    text_center(y + 12, L->sub, pc('y'), pc('R'), 3);
    char s[64];
    snprintf(s, sizeof s, "FIND THE %s AND THE %s", L->need[0] == SP_RP2350 ? "RP2350" : "HDMI SOCKET",
             L->need[1] == SP_PSRAM ? "PSRAM" : "FRANK PCB");
    text_center(y + 40, s, pc('l'), -1, 1);
}

/* ---- the demo: Dev plays himself on the title's behalf ---- */
static int bot_jump;
static void bot_input(void) {
    const int px = (pl.x >> 4) + 5, py = (pl.y >> 4) + 14;
    const int fps = in.fps;
    memset(&in, 0, sizeof in);
    in.fps = fps;   /* (the viewer's F still counts) */
    in.right = 1;
    /* the nearest enemy in reach, at about Dev's height */
    int best = 9999, bdx = 0;
    for (int i = 0; i < NENT; i++) {
        const ent_t *e = &ent[i];
        if (e->kind < E_ZOMBIE || e->kind > E_BLOB || e->hp <= 0) continue;
        const int dx = (e->x >> 4) + e->w / 2 - px, dy = (e->y >> 4) + e->h / 2 - py;
        const int adx = dx < 0 ? -dx : dx;
        if (!(adx < 150 && dy > -36 && dy < 30 && adx < best)) continue;
        int clear = 1;   /* a line of fire to it */
        for (int k = 8; k < adx && clear; k += 8) clear = !blocks(px + (dx < 0 ? -k : k), py + 1);
        if (clear) best = adx, bdx = dx;
    }
    if (best < 150) {
        if (bdx > 0 && best < 120) in.right = 0;
        if (bdx < 0) in.right = 0, in.left = pl.dir > 0;
        if ((bdx > 0) == (pl.dir > 0) || best < 40) in.fire = !pl.fire_t && (frame & 1);
        if (best < 34 && bdx > 0) in.left = 1, in.right = 0;   /* too close: back off */
    }
    for (int i = 0; i < NENT; i++) {   /* a drone overhead: aim up at it */
        const ent_t *e = &ent[i];
        if (e->kind != E_DRONE || e->hp <= 0) continue;
        const int dx = (e->x >> 4) + 8 - px, dy = (e->y >> 4) + 5 - py;
        if (dy < -16 && dy > -110 && dx * pl.dir > -10 && dx * pl.dir < -dy + 20) in.up = 1, in.fire = !pl.fire_t && (frame & 1);
    }
    if (door_open)   /* the exit is open: to it */
        for (int i = 0; i < NENT; i++)
            if (ent[i].kind == E_DOOR) {
                const int ddx = (ent[i].x >> 4) + 16 - px;
                in.left = ddx < -4, in.right = ddx > 4, in.fire = 0;
            }
    /* walls and gaps ahead: jump */
    const int ahead = pl.dir > 0 ? px + 12 : px - 12;
    const int wall = blocks(ahead, py + 8) || blocks(ahead, py - 6);
    const int k = solid_at(ahead + pl.dir * 6, py + 18);
    const int gap = !(k == 1 || k == 2 || k == 4 || k == 5);
    if (pl.ground && (wall || gap) && !bot_jump && (in.left || in.right)) bot_jump = 18;
    if (bot_jump) in.jump = bot_jump > 1, bot_jump--;
    if (pl.ammo == 0 && !pl.reload_t) in.reload = 1;
}

/* ---- the level, played: 1 done, 0 out of lives, -1 quit ---- */
int game_demo;   /* a demo: the bot plays, a key ends it */
int game_run(int lv, int *score, int *lives) {
    level_ = lv, score_ = *score, lives_ = *lives;
    load(lv);
    pal_fade(0);
    make_shadows();
    if (game_at_boss) {   /* run zopa.rsp boss: by the arena, the parts in hand */
        int best = -1;
        for (int i = 0; i < NENT; i++)
            if (ent[i].kind == E_FLAG && (best < 0 || ent[i].x > ent[best].x)) best = i;
        if (best >= 0) ent[best].state = 1, pl.check_x = ent[best].x + 4 * SUB, pl.check_y = ent[best].y + 12 * SUB;
        for (int k = 0; k < 3; k++) have[k] = L->need[k] >= 0;
    }
    respawn();
    pl.inv = 0;
#ifdef DEATHTEST
    if (getenv("DT")) pl.x = atoi(getenv("DT")) * 16 * SUB, pl.hp = 1, camera_update(1);
    if (getenv("CHIPAT")) {
        ent_t *c = spawn_chip((pl.x >> 4) + atoi(getenv("CHIPAT")), (pl.y >> 4) + 20, -1);
        pl.hp = 4;
        if (c) c->vy = c->vx = 0, c->cool = 999, c->dir = -1;
    }
#endif
    hud_sig[11] = -1;
    camera_update(1);
    door_open = door_anim = won = paused = quit = 0;
    frame = 0, bot_jump = 0, peak = peak_shown = peak_at = 0;
    intro_t = 200;
    music_play(lv == 0 ? SONG_WAREHOUSE : SONG_REFLOW);
    int fade = 0, outro = 0, result = 1;
    unsigned last = fk_frame_count();
    unsigned long long t0 = fk_time_us(), fps_t = t0;
    int fps = 0, fps_n = 0, work_us = 0;
    for (;;) {
        input_poll();
        if (PRESSED(fps)) show_fps = !show_fps;
        if (game_demo) {
            if ((in.any || in.esc) && frame > 30) { result = -1; break; }
            bot_input();
            static int far_x, far_t;   /* stuck for four seconds, or long enough: the end */
            if (frame < 2 || pl.x > far_x + 32 * SUB || pl.x < far_x - 96 * SUB) far_x = pl.x, far_t = frame;
            if (boss_active || boss_dead) far_t = frame;   /* the fight is not being stuck */
            if (frame > 60 * (game_at_boss ? 150 : 45) || frame - far_t > 240) result = -1, outro = 1;
        }
        if (PRESSED(pause) || (PRESSED(esc) && !paused)) paused = !paused, fk_sound_stop(-1), fly_voice = -1;
        if (paused && in.enter) { result = -1; break; }
        unsigned now = fk_frame_count();
        int steps = (int)(now - last);
        last = now;
        if (steps < 1) steps = 1;
        if (steps > 3) steps = 3;
        for (int s = 0; s < steps && !paused; s++) {
            frame++;
            player_update();
            pellets_update();
            enemies_update();
            if (boss && !boss_active && boss->state != 9 && (pl.x >> 8) >= gate_x + 2 && !pl.dead_t) {   /* in: the gate shuts */
                boss_active = 1, boss_intro = 110, boss->t = 0;
                gate(1);
                shake = 20;
                sfx(SFX_STOMP, -1), sfx(SFX_ROAR, boss->x >> 4);
            }
            particles_update();
            camera_update(0);
            if (shake) shake--;
            if (flash_t) flash_t--, pal_flash(flash_t * 40);
            if (intro_t) intro_t--;
            pal_cycle(frame);
            {   /* each part of the level has its song */
                const int tx = pl.x >> 8;
                if (lv == 0) music_area(tx < 57 ? SONG_WAREHOUSE : tx < 100 ? SONG_STORAGE : SONG_DANGER);
                else if (boss_active) music_area(SONG_BOSS);
                else if (boss_dead) music_area(SONG_TALLY);
                else music_area(tx < 66 ? SONG_REFLOW : tx < 112 ? SONG_OVEN : SONG_DANGER);
            }
            in_prev.fire = in.fire, in_prev.jump = in.jump, in_prev.reload = in.reload;
            if (pl.dead_t > DEATH_FRAMES) {
                lives_--;
                if (lives_ <= 0) { result = 0, outro = 1; break; }
                respawn();
                camera_update(1);
            }
            if (won) { result = 1, outro = 1; break; }
        }
        if (fade < 256 && !outro) fade += 16, pal_fade(fade);
        PROF(0);
        draw_world();
        draw_hud();
        draw_banner();
        if (game_demo && (frame / 30) & 1) text_draw(SW - 40, 4, "DEMO", pc('y'), pc('k'), 1);
        PROF(5);
        if (paused) {
            fk_gfx_fill(60, 70, 200, 60, pc('k'));
            fk_gfx_rect(60, 70, 200, 60, pc('y'));
            text_center(80, "PAUSED", pc('y'), -1, 3);
            text_center(108, "P: PLAY ON   ENTER: QUIT", pc('w'), -1, 1);
        }
        if (show_fps) {   /* F: the frame rate, the time a frame takes, where it goes */
            char t[64];
            fk_gfx_info_t gi;
            fk_gfx_info(&gi);
            memcpy(profs[gi.psram], prof, sizeof prof);
            snprintf(t, sizeof t, "%d FPS  %d.%d / %d.%d MS  PEAK %d.%d", fps, work2[0] / 1000, work2[0] / 100 % 10,
                     work2[1] / 1000, work2[1] / 100 % 10, peak_shown / 1000, peak_shown / 100 % 10);
            fk_gfx_fill(0, 0, text_w(t, 1) + 4, 10, pc('k'));
            text_draw(2, 1, t, pc('l'), -1, 1);
            const int *q = profs[1];   /* the PSRAM buffer's frame: the slower */
            snprintf(t, sizeof t, "LOGIC %d WALL %d TILES %d THINGS %d PANEL %d MUSIC %d", q[0], q[1], q[3], q[4], q[5], q[6]);
            fk_gfx_fill(0, 10, text_w(t, 1) + 4, 10, pc('k'));
            text_draw(2, 11, t, pc('y'), -1, 1);
        }
        prof_t = fk_time_us();
        music_pump();
        PROF(6);
        work_us = (int)(fk_time_us() - t0);
        {
            fk_gfx_info_t gi;
            fk_gfx_info(&gi);
            work2[gi.psram] = work_us;
            if (work_us > peak) peak = work_us;
            if (frame - peak_at > 600) peak_shown = peak, peak = 0, peak_at = frame;
        }
        fk_gfx_flip();
        t0 = prof_t = fk_time_us();
        if (++fps_n == 60) fps = (int)(60000000ull / (t0 - fps_t)), fps_t = t0, fps_n = 0;
        if (outro) {   /* a fade out over the last picture */
            for (int f = 256; f >= 0; f -= 12) {
                pal_fade(f);
                music_pump();
                fk_gfx_vsync();
            }
            break;
        }
    }
    if (fly_voice >= 0) sfx_stop(fly_voice), fly_voice = -1;
    flash_t = 0, pal_flash(0);
    *score = score_, *lives = lives_;
    return result;
}

/* the tally's numbers */
int game_kills(void) { return kills; }
int game_parts(int *total) { *total = parts_total; return parts_got; }
