/* Dangerous Dev: Dev's body as a puppet. His head is pixel art (art.c); his
 * torso, arms, legs and shotgun are drawn between joints, outlined and
 * shaded, so every pose (a stride, the gun carried across the chest,
 * shouldered, aimed up) is a list of points.
 * The canvas is 28x36, facing right, the floor under row 35.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "game.h"

typedef struct { float x, y; } pt;
static img_t cv;
static float lo(float a, float b) { return a < b ? a : b; }   /* (the board's C library has no fminf) */
static float hi(float a, float b) { return a > b ? a : b; }

static void put(int x, int y, int c) {
    if (x >= 0 && y >= 0 && x < cv.w && y < cv.h) cv.px[y * cv.w + x] = (u8)c;
}
/* a segment a..b of radius r: solid c, or shaded across it (light on the side
 * the normal n points to, dark on the other) */
static void seg(pt a, pt b, float r, int c, int light, int dark) {
    const float dx = b.x - a.x, dy = b.y - a.y, len = sqrtf(dx * dx + dy * dy) + 0.0001f;
    float nx = -dy / len, ny = dx / len;          /* the side facing up-front is lit */
    if (ny > 0 || (ny == 0 && nx < 0)) nx = -nx, ny = -ny;
    const int x0 = (int)floorf(lo(a.x, b.x) - r - 1), x1 = (int)ceilf(hi(a.x, b.x) + r + 1);
    const int y0 = (int)floorf(lo(a.y, b.y) - r - 1), y1 = (int)ceilf(hi(a.y, b.y) + r + 1);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            const float px = x + 0.5f - a.x, py = y + 0.5f - a.y;
            float t = (px * dx + py * dy) / (len * len);
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            const float qx = px - t * dx, qy = py - t * dy;
            if (qx * qx + qy * qy > r * r) continue;
            const float side = qx * nx + qy * ny;
            int col = c;
            if (light >= 0 && side > r * 0.45f) col = light;
            if (dark >= 0 && side < -r * 0.4f) col = dark;
            put(x, y, col);
        }
}
static void outline(pt a, pt b, float r) { seg(a, b, r + 1.0f, pc('k'), -1, -1); }

/* the shotgun from the butt to the muzzle: a tall butt narrowing to the
 * wrist, the receiver, a thin barrel, the pump under it (pulled back by pump) */
static void gun(pt st, pt mz, float pump) {
    const float dx = mz.x - st.x, dy = mz.y - st.y, len = sqrtf(dx * dx + dy * dy) + 0.001f;
    const float ux = -dy / len, uy = dx / len;   /* across the gun, downwards for a gun pointing right */
    const float under = uy > 0 ? 1 : -1;
#define AT(t) ((pt){st.x + dx * (t), st.y + dy * (t)})
#define LOW(t, o) ((pt){st.x + dx * (t) + ux * (o) * under, st.y + dy * (t) + uy * (o) * under})
    outline(AT(0.02f), AT(0.1f), 1.4f), outline(AT(0.1f), AT(0.3f), 0.8f), outline(AT(0.28f), AT(0.42f), 1.0f);
    outline(AT(0.42f), AT(1), 0.45f), outline(LOW(0.5f - pump, 0.9f), LOW(0.7f - pump, 0.9f), 0.9f);
    seg(AT(0.02f), AT(0.1f), 1.4f, pc('n'), pc('q'), pc('N'));             /* the butt */
    seg(AT(0.1f), AT(0.3f), 0.8f, pc('n'), pc('q'), pc('N'));              /* the wrist of the stock */
    seg(AT(0.28f), AT(0.42f), 1.0f, pc('G'), pc('g'), pc('d'));            /* the receiver */
    seg(AT(0.42f), AT(1), 0.45f, pc('g'), pc('W'), pc('G'));               /* the barrel */
    seg(LOW(0.5f - pump, 0.9f), LOW(0.7f - pump, 0.9f), 0.9f, pc('n'), pc('q'), pc('N'));   /* the pump */
#undef AT
#undef LOW
}

typedef struct {
    float bob;                    /* the body up (-) or down (+) */
    pt fh, fk, fa, ft;            /* the far leg: hip, knee, ankle, toe */
    pt nh, nk, na, nt;            /* the near leg */
    pt gs, gm;                    /* the gun: stock, muzzle (gs.x < 0: none) */
    float pump;
    pt fs, fe, fw;                /* the far arm: shoulder, elbow, hand (on the forend) */
    pt ns, ne, nw;                /* the near arm (on the grip) */
} pose_t;

/* how a body looks: its head (pixel art), clothes, how it stands */
typedef struct {
    img_t head;                   /* 28 wide, drawn from row 0 */
    float head_dx, head_dy, hunch;   /* the head moved; the neck pushed forward */
    int shirt, shirt_l, shirt_d;
    int near_c, near_l, near_d, far_c, far_l, far_d;   /* trousers */
    int shoe, shoe_l, shoe_d;     /* -1: bare feet (skin) */
    int skin, skin_d, sleeve_l;   /* sleeve_l: how much of the upper arm the sleeve covers (0..10) */
    int belt;                     /* -1: none */
    int mark;                     /* 1: a Z0PA "Z" on the shirt; 2: blood on it too */
    int board;                    /* 1: a Z0PA board in the near hand */
    int width;                    /* the canvas: 28, or wider for the gun's room in front */
} style_t;
static const style_t *st;

/* a shoe under the ankle a, pointing towards toe: square to the screen, a
 * flat sole, a heel three pixels high, the toe cap two; a lifted foot is the
 * same shoe higher up, never tilted */
static void shoe(pt a, pt toe) {
    const int fwd = toe.x >= a.x ? 1 : -1;
    int len = (int)(fabsf(toe.x - a.x) + 0.5f);
    if (len < 3) len = 3;
    const int sole = (int)(a.y + 2.2f), ax = (int)a.x;
    const int x0 = fwd > 0 ? ax - 1 : ax - len, x1 = fwd > 0 ? ax + len : ax + 1;   /* heel .. toe, left .. right */
    for (int x = x0 - 1; x <= x1 + 1; x++)   /* the outline: under, over, the ends */
        put(x, sole + 1, pc('k'));
    for (int x = x0; x <= x1; x++) {
        const int toe_part = fwd > 0 ? x > x1 - 2 : x < x0 + 2;
        put(x, toe_part ? sole - 2 : sole - 3, pc('k'));
    }
    for (int y = sole - 2; y <= sole; y++) put(x0 - 1, y, pc('k')), put(x1 + 1, y, pc('k'));
    put(fwd > 0 ? x1 + 1 : x0 - 1, sole - 2, 0);   /* the toe's top corner rounded off */
    for (int x = x0; x <= x1; x++) {
        const int toe_part = fwd > 0 ? x > x1 - 2 : x < x0 + 2;
        for (int y = toe_part ? sole - 1 : sole - 2; y <= sole; y++)
            put(x, y, y == sole ? st->shoe_d : toe_part ? st->shoe_l : st->shoe);
    }
    if (st->shoe == pc('W')) put(ax + fwd, sole - 1, pc('r'));   /* a red flash on the side */
}
static void leg_s(pt h, pt k, pt a, pt toe, int c, int light, int dark) {
    outline(h, k, 2.6f), outline(k, a, 2.2f);
    seg(h, k, 2.6f, c, light, dark), seg(k, a, 2.2f, c, light, dark);
    if (st->mark == 2) put((int)(k.x + 1), (int)k.y, pc('X')), put((int)k.x, (int)(k.y + 2), pc('N'));   /* torn, dirty */
    shoe(a, toe);
}
static void arm_s(pt s, pt e, pt hd, int sleeve, int sleeve_dark) {
    const float f = st->sleeve_l / 10.0f;
    pt m = {s.x + (e.x - s.x) * f, s.y + (e.y - s.y) * f};
    outline(s, e, 1.6f), outline(e, hd, 1.3f), outline(hd, hd, 1.7f);
    seg(s, e, 1.4f, st->skin, -1, st->skin_d), seg(e, hd, 1.3f, st->skin, -1, st->skin_d);
    if (f > 0) seg(s, m, 1.9f, sleeve, -1, sleeve_dark);
    seg(hd, hd, 1.7f, st->skin, -1, st->skin_d);
}
static void board_at(pt c) {   /* a small Z0PA board held up */
    for (int y = -3; y <= 3; y++)
        for (int x = -5; x <= 5; x++) {
            int col = (y == -3 || y == 3 || x == -5 || x == 5) ? pc('k') : y == -2 ? pc('l') : pc('e');
            if (col == pc('e') && ((x + 5) * 3 + y) % 5 == 0) col = pc('u');
            if (x >= 1 && x <= 3 && y >= -1 && y <= 1) col = pc('d');
            put((int)c.x + x, (int)c.y + y, col);
        }
}

static img_t draw_pose(const pose_t *p) {
    cv = img_new(st->width, 36);
    const float b = p->bob;
#define B(q) ((pt){(q).x, (q).y + b})
    /* behind: the far leg, the far arm; then the near leg, the torso, the head */
    leg_s(p->fh, p->fk, p->fa, p->ft, st->far_c, st->far_l, st->far_d);
    if (p->fs.x > 0 && p->gs.x < 0) arm_s(B(p->fs), B(p->fe), B(p->fw), st->shirt_d, pc('k'));
    leg_s(p->nh, p->nk, p->na, p->nt, st->near_c, st->near_l, st->near_d);
    {   /* the torso */
        pt n = {13.2f + st->hunch, 18.5f + b}, w = {13.2f, 22.5f + b};
        outline(n, w, 4.6f);
        seg(n, w, 4.6f, st->shirt, st->shirt_l, st->shirt_d);
        if (st->belt >= 0) {
            for (int x = 9; x <= 17; x++) put(x, (int)(26 + b), x == 9 || x == 17 ? pc('k') : st->belt);
            put(16, (int)(26 + b), pc('Y'));
        }
        if (st->mark) {   /* a Z on the chest */
            static const char *z[4] = {"111", "001", "010", "111"};
            for (int y = 0; y < 4; y++)
                for (int x = 0; x < 3; x++)
                    if (z[y][x] == '1') put((int)(13 + st->hunch / 2) + x, (int)(19 + b) + y, pc('y'));
        }
        if (st->mark == 2) {   /* blood */
            put(11, (int)(18 + b), pc('R')), put(12, (int)(18 + b), pc('r')), put(11, (int)(19 + b), pc('R'));
            put(16, (int)(23 + b), pc('R')), put(15, (int)(24 + b), pc('R')), put(10, (int)(24 + b), pc('r'));
        }
    }
    for (int y = 0; y < st->head.h; y++)
        for (int x = 0; x < 28; x++)
            if (st->head.px[y * 28 + x]) put(x + (int)st->head_dx, (int)(y + b + st->head_dy), st->head.px[y * 28 + x]);
    if (p->gs.x >= 0) {
        if (p->fs.x > 0) arm_s(B(p->fs), B(p->fe), B(p->fw), st->shirt_d, pc('k'));   /* the hand on the forend */
        gun(B(p->gs), B(p->gm), p->pump);
    }
    if (st->board) board_at(B(p->nw));
    if (p->ns.x > 0) arm_s(B(p->ns), B(p->ne), B(p->nw), st->shirt, st->shirt_d);
#undef B
    return cv;
}

static img_t dev_head;
static style_t dev_style;
static void make_dev_style(void) {
    style_t d = {dev_head, 0, 0, 0, pc('c'), pc('Q'), pc('C'), pc('j'), pc('K'), pc('J'), pc('J'), pc('j'), pc('B'),
                 pc('W'), pc('w'), pc('G'), pc('s'), pc('S'), 5, pc('N'), 0, 0, DEV_W};
    dev_style = d;
}

/* the poses (facing right) */
#define P(x, y) {(x), (y)}
/* the gun carried across the chest: the butt at the front of the hip, the barrel up past the shoulder */
#define CARRY P(11, 27), P(22.5f, 10), 0, P(12, 18.5f), P(15, 22), P(18.5f, 17), P(14, 18.5f), P(11, 22), P(13.5f, 24)
/* shouldered: the butt in the shoulder's pocket, the cheek down on the stock; the elbow out and low */
#define AIM(pump) P(14.5f, 16), P(33, 15), (pump), P(12, 18.5f), P(18, 21), P(23.5f - (pump) * 18, 17.5f), P(14, 18.5f), P(15, 22), P(18.5f, 17.5f)
static const pose_t poses[] = {
    /* stand */
    {0, P(12, 26), P(11.5f, 30), P(11.5f, 33), P(15, 33), P(15, 26), P(15.5f, 30), P(16, 33), P(19.5f, 33), CARRY},
    /* walk: contact (near foot ahead), passing, contact (far foot ahead), passing */
    {0.5f, P(12, 26), P(9.5f, 29.5f), P(7, 32), P(9.5f, 33.6f), P(15, 26), P(17.5f, 29.5f), P(19.5f, 33), P(23, 32.4f), CARRY},
    {-1, P(12, 25), P(14, 28.5f), P(12, 31), P(15, 31), P(15, 25), P(15, 29.5f), P(14.5f, 33), P(18, 33), CARRY},
    {0.5f, P(12, 26), P(15, 29.5f), P(17, 33), P(20.5f, 32.4f), P(15, 26), P(12.5f, 29.5f), P(10, 32), P(12.5f, 33.6f), CARRY},
    {-1, P(12, 25), P(12, 29.5f), P(11.5f, 33), P(15, 33), P(15, 25), P(17, 28.5f), P(15, 31), P(18, 31), CARRY},
    /* jump: knees up */
    {-1, P(12, 25), P(15.5f, 27), P(12, 30.5f), P(15, 31.5f), P(15, 25), P(19, 26.5f), P(17, 30), P(20.5f, 30.5f), CARRY},
    /* fall: legs down, apart */
    {0, P(12, 26), P(10, 30), P(9, 34), P(12, 34.5f), P(15, 26), P(17, 30), P(17, 34), P(20.5f, 34), CARRY},
    /* shoot: planted, the gun at the shoulder */
    {0, P(12, 26), P(10, 30), P(8.5f, 33), P(12, 33), P(15, 26), P(17, 30), P(18.5f, 33), P(22, 33), AIM(0)},
    /* up: the gun pointed high, the butt still at the shoulder */
    {0, P(12, 26), P(10.5f, 30), P(9.5f, 33), P(13, 33), P(15, 26), P(16.5f, 30), P(17.5f, 33), P(21, 33), P(14, 17.5f), P(25, 1.5f), 0,
     P(12, 18.5f), P(16.5f, 18.5f), P(20, 9.5f), P(14, 18.5f), P(14.5f, 22.5f), P(16.5f, 15.5f)},
    /* kneel: down on a knee (the body lowered by bob), the gun level just above the floor (Z) */
    {7, P(12, 30), P(9, 33), P(5.5f, 33.5f), P(4, 32.5f), P(15, 30), P(20, 30), P(20, 33.5f), P(23.5f, 33.5f),
     P(14.5f, 16), P(32, 19.5f), 0, P(12, 18.5f), P(19, 21.5f), P(25, 18.5f), P(14, 18.5f), P(15, 22), P(18, 17.5f)},
    /* down: standing, the gun pointed down in front (Down) */
    {0, P(12, 26), P(10, 30), P(8.5f, 33), P(12, 33), P(15, 26), P(17, 30), P(18.5f, 33), P(22, 33), P(14.5f, 17), P(30, 28), 0,
     P(12, 18.5f), P(17, 22.5f), P(23, 23), P(14, 18.5f), P(13.5f, 22.5f), P(17.5f, 20.5f)},
    /* reload: the pump pulled back */
    {0, P(12, 26), P(10, 30), P(8.5f, 33), P(12, 33), P(15, 26), P(17, 30), P(18.5f, 33), P(22, 33), AIM(0.18f)},
    /* hurt: thrown back, the gun flung up */
    {0, P(12, 26), P(9.5f, 29.5f), P(7, 33), P(10.5f, 33), P(15, 26), P(17, 29.5f), P(18, 33), P(21.5f, 33), P(12, 24), P(19, 7), 0,
     P(12, 18.5f), P(14, 15), P(16.5f, 12), P(14, 18.5f), P(12, 22), P(13, 21.5f)},
    /* load: the gun held low and canted, a shell going into the port */
    {0, P(12, 26), P(11.5f, 30), P(11.5f, 33), P(15, 33), P(15, 26), P(15.5f, 30), P(16, 33), P(19.5f, 33), P(9, 24), P(28, 15), 0,
     P(12, 18.5f), P(17, 22), P(21, 19.5f), P(14, 18.5f), P(12, 22.5f), P(13.5f, 23)},
};
static const int pose_sp[] = {SP_DEV_STAND, SP_DEV_WALK1, SP_DEV_WALK2, SP_DEV_WALK3, SP_DEV_WALK4, SP_DEV_JUMP, SP_DEV_FALL,
                              SP_DEV_SHOOT, SP_DEV_UP, SP_DEV_KNEEL, SP_DEV_DUCK, SP_DEV_RELOAD, SP_DEV_HURT, SP_DEV_LOAD};

static void set_sp(int id, img_t a) {
    spr[id][0] = a, spr[id][1] = img_flip(a);
    spr_white[id][0] = img_white(spr[id][0], pc('w'));
    spr_white[id][1] = img_white(spr[id][1], pc('w'));
}

void dev_puppet(void) {
    dev_head = img_new(28, 15);
    const img_t *old = &spr[SP_DEV_STAND][0];   /* (art.c's frame: its head is kept) */
    memcpy(dev_head.px, old->px, 28 * 15);
    make_dev_style();
    st = &dev_style;
    for (int i = 0; i < (int)(sizeof poses / sizeof poses[0]); i++) set_sp(pose_sp[i], draw_pose(&poses[i]));
}

/* falling down dead: legs together, arms down, no gun */
void dev_fall_pose(img_t *out) {
    const pose_t p = {0, P(12.5f, 26), P(12.5f, 30), P(12.5f, 33), P(16, 33), P(14.5f, 26), P(14.5f, 30), P(14.5f, 33), P(18, 33),
                      P(-1, 0), P(0, 0), 0, P(-1, 0), P(0, 0), P(0, 0), P(14, 18.5f), P(14, 22.5f), P(15, 25.5f)};
    style_t narrow = dev_style;   /* (no gun: the usual width) */
    narrow.width = 28;
    st = &narrow;
    *out = draw_pose(&p);
}

/* ---- the Z0PA fans ---- */
#define NOGUN P(-1, 0), P(0, 0), 0
/* the zombie: hunched, one arm out in front, the other hanging, a shamble */
static const pose_t zom_poses[] = {
    {0.5f, P(12, 26), P(9.5f, 29.5f), P(7.5f, 33), P(10.5f, 33.6f), P(15, 26), P(17.5f, 29.5f), P(19, 33), P(22, 33), NOGUN,
     P(13, 19), P(18, 20.5f), P(23, 19.5f), P(15, 19), P(16, 24), P(18.5f, 26)},
    {-0.5f, P(12, 25), P(13.5f, 28.5f), P(11.5f, 31.5f), P(14.5f, 31.5f), P(15, 25), P(15, 29.5f), P(14.5f, 33), P(17.5f, 33), NOGUN,
     P(13, 19), P(18, 20), P(23.5f, 18.5f), P(15, 19), P(15, 24), P(16, 27)},
    {0.5f, P(12, 26), P(15, 29.5f), P(17, 33), P(20, 32.6f), P(15, 26), P(12.5f, 29.5f), P(10, 33), P(13, 33.6f), NOGUN,
     P(13, 19), P(18, 21), P(23, 20.5f), P(15, 19), P(14, 24), P(13.5f, 27)},
    {-0.5f, P(12, 25), P(12, 29.5f), P(11.5f, 33), P(14.5f, 33), P(15, 25), P(17, 28.5f), P(15, 31.5f), P(18, 31.5f), NOGUN,
     P(13, 19), P(18, 20), P(23.5f, 19), P(15, 19), P(15.5f, 24), P(17, 26.5f)},
    /* the wind-up: arms raised back over the head */
    {0, P(12, 26), P(10, 30), P(9, 33), P(12, 33), P(15, 26), P(17, 30), P(18, 33), P(21, 33), NOGUN,
     P(13, 19), P(11, 13.5f), P(14, 9), P(15, 19), P(13.5f, 13), P(17, 9.5f)},
    /* the lunge: both arms thrust far forward */
    {1, P(12, 26), P(9, 30), P(7, 33), P(10, 33.6f), P(15, 26), P(18.5f, 29.5f), P(20.5f, 33), P(24, 33), NOGUN,
     P(13, 19), P(19, 19.5f), P(26, 19), P(15, 19), P(20.5f, 20.5f), P(27, 21)},
};
static const int zom_sp[] = {SP_ZOM_WALK1, SP_ZOM_WALK2, SP_ZOM_WALK3, SP_ZOM_WALK4, SP_ZOM_ATK1, SP_ZOM_ATK2};
/* the thrower: walks, then a board up behind the head and out */
static const pose_t fan_poses[] = {
    {0.5f, P(12, 26), P(9.5f, 29.5f), P(7, 33), P(10, 33.6f), P(15, 26), P(17.5f, 29.5f), P(19.5f, 33), P(23, 32.6f), NOGUN,
     P(12.5f, 19), P(14.5f, 23.5f), P(17.5f, 25), P(14.5f, 19), P(12, 23.5f), P(10, 25.5f)},
    {-1, P(12, 25), P(14, 28.5f), P(12, 31), P(15, 31), P(15, 25), P(15, 29.5f), P(14.5f, 33), P(18, 33), NOGUN,
     P(12.5f, 19), P(13, 24), P(14, 27), P(14.5f, 19), P(14, 24), P(15, 27)},
    {0.5f, P(12, 26), P(15, 29.5f), P(17, 33), P(20.5f, 32.6f), P(15, 26), P(12.5f, 29.5f), P(10, 32), P(12.5f, 33.6f), NOGUN,
     P(12.5f, 19), P(11, 23.5f), P(9, 25.5f), P(14.5f, 19), P(16.5f, 23.5f), P(19, 25)},
    {-1, P(12, 25), P(12, 29.5f), P(11.5f, 33), P(15, 33), P(15, 25), P(17, 28.5f), P(15, 31), P(18, 31), NOGUN,
     P(12.5f, 19), P(13, 24), P(14, 27), P(14.5f, 19), P(14, 24), P(15, 27)},
    /* the board up behind the head */
    {0, P(12, 26), P(10, 30), P(9, 33), P(12, 33), P(15, 26), P(17, 30), P(18, 33), P(21, 33), NOGUN,
     P(12.5f, 19), P(15.5f, 22), P(18, 20), P(14.5f, 19), P(11, 15), P(8, 9)},
    /* thrown: the arm out in front */
    {0.5f, P(12, 26), P(9.5f, 30), P(8, 33), P(11, 33.6f), P(15, 26), P(18, 29.5f), P(20, 33), P(23.5f, 33), NOGUN,
     P(12.5f, 19), P(12, 23.5f), P(10.5f, 26), P(14.5f, 19), P(19.5f, 18.5f), P(24.5f, 20)},
};
static const int fan_sp[] = {SP_FAN_WALK1, SP_FAN_WALK2, SP_FAN_WALK3, SP_FAN_WALK4, SP_FAN_THROW1, SP_FAN_THROW2};

/* the heads, from the old frames (art.c): rows 0..13, moved into a 28-wide canvas */
static img_t take_head(int sp, int rows, int dx) {
    img_t h = img_new(28, rows);
    const img_t *a = &spr[sp][0];
    for (int y = 0; y < rows && y < a->h; y++)
        for (int x = 0; x < a->w; x++)
            if (x + dx >= 0 && x + dx < 28) h.px[y * 28 + x + dx] = a->px[y * a->w + x];
    return h;
}

void fan_puppets(void) {
    /* the zombie fan: green skin, a bloodied Z0PA T-shirt, torn brown trousers, bare feet */
    style_t z = {take_head(SP_ZOM_WALK1, 14, 2), 2, 4, 2.5f, pc('e'), pc('l'), pc('E'), pc('x'), pc('q'), pc('X'), pc('X'), pc('x'), pc('N'),
                 pc('D'), pc('G'), pc('k'), pc('z'), pc('Z'), 4, -1, 2, 0, 28};
    st = &z;
    for (int i = 0; i < 6; i++) set_sp(zom_sp[i], draw_pose(&zom_poses[i]));
    /* the thrower: a purple hoodie and glasses, jeans, sneakers; a board in hand to throw */
    style_t f = {take_head(SP_FAN_WALK1, 14, 2), 1, 2, 1, pc('p'), pc('m'), pc('P'), pc('j'), pc('K'), pc('J'), pc('J'), pc('j'), pc('B'),
                 pc('W'), pc('w'), pc('G'), pc('z'), pc('Z'), 10, -1, 0, 0, 28};
    st = &f;
    for (int i = 0; i < 6; i++) {
        f.board = i == 4;   /* the board in hand, up behind the head */
        set_sp(fan_sp[i], draw_pose(&fan_poses[i]));
    }
}
