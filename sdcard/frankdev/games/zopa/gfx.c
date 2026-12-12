/* Dangerous Dev: the palette, pictures, the font, the tiles and the backdrop,
 * all made when the game starts.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "game.h"

/* ---- the palette ---- */
static const struct { char ch; unsigned rgb; } artpal[] = {
    {'k', 0x141018}, {'w', 0xFFFFFF}, {'W', 0xC8C8D4}, {'g', 0x8C90A0}, {'G', 0x4C5060}, {'r', 0xE83C2C},
    {'R', 0x981C10}, {'o', 0xF08C28}, {'y', 0xF8E058}, {'Y', 0xB88820}, {'s', 0xF8C49C}, {'S', 0xC8805C},
    {'b', 0x3C60E8}, {'B', 0x1C2C98}, {'c', 0x68D0F8}, {'C', 0x2C80B8}, {'n', 0xA0602C}, {'N', 0x5C3414},
    {'p', 0xA04CD8}, {'P', 0x5C2884}, {'e', 0x2CA848}, {'E', 0x106824}, {'l', 0x9CF074}, {'z', 0x9CBC7C},
    {'Z', 0x5C7C4C}, {'m', 0xE86C98}, {'h', 0x4C2C18}, {'j', 0x4C6CCC}, {'J', 0x2C4080}, {'x', 0x7C5028},
    {'X', 0x482C14}, {'q', 0xAC7440}, {'u', 0xECC464}, {'t', 0xE4D4A4}, {'v', 0x30C4A4}, {'d', 0x26262E},
    {'D', 0x3A3A48}, {'a', 0xFFFFB0}, {'A', 0x6884A8}, {'i', 0xC82060}, {'O', 0x783414}, {'f', 0xFFF8D8},
    {'F', 0xFFB444}, {'T', 0xB8A878}, {'H', 0x7C1820}, {'V', 0x1C8070}, {'Q', 0xB4F0FF}, {'K', 0x7894F0}, {0, 0},
};
static unsigned basepal[256];
static int fade_lv = 256, flash_lv;
static u8 letter_ix[128];

int pc(int ch) { return ch > 0 && ch < 128 ? letter_ix[ch] : 0; }

static void apply(int i) {
    unsigned c = basepal[i];
    int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    r = r * fade_lv >> 8, g = g * fade_lv >> 8, b = b * fade_lv >> 8;
    if (flash_lv) r += (255 - r) * flash_lv >> 8, g += (255 - g) * flash_lv >> 8, b += (255 - b) * flash_lv >> 8;
    fk_gfx_palette(i, (unsigned)(r << 16 | g << 8 | b));
}
static void setpal(int i, unsigned rgb) { basepal[i] = rgb, apply(i); }
static unsigned mix(unsigned a, unsigned b, int t) {   /* t 0..256 */
    int r = (a >> 16 & 255) + (((int)(b >> 16 & 255) - (int)(a >> 16 & 255)) * t >> 8);
    int g = (a >> 8 & 255) + (((int)(b >> 8 & 255) - (int)(a >> 8 & 255)) * t >> 8);
    int bl = (a & 255) + (((int)(b & 255) - (int)(a & 255)) * t >> 8);
    return (unsigned)(r << 16 | g << 8 | bl);
}
static void ramp3(int at, int n, unsigned a, unsigned b, unsigned c) {
    for (int i = 0; i < n; i++) {
        const int t = i * 512 / (n - 1);
        setpal(at + i, t < 256 ? mix(a, b, t) : mix(b, c, t - 256));
    }
}

void pal_init(void) {
    for (int i = 0; i < 256; i++) basepal[i] = 0;
    setpal(0, 0x000000);
    for (int i = 0; artpal[i].ch; i++) letter_ix[(int)artpal[i].ch] = (u8)(1 + i), setpal(1 + i, artpal[i].rgb);
    ramp3(R_BRICK, 8, 0x1C0C0C, 0x6C2C20, 0xB86848);
    ramp3(R_CONC, 8, 0x1C1C24, 0x5C5C68, 0xA8A8B4);
    ramp3(R_STEEL, 8, 0x101828, 0x3C5070, 0x9CB8D8);
    ramp3(R_WOOD, 8, 0x2C1808, 0x8C5828, 0xE0A860);
    ramp3(R_GLOW, 16, 0x000000, 0x802000, 0xFFE080);
    ramp3(R_HUD, 8, 0x0C0C14, 0x3C4050, 0x9CA0B4);
    ramp3(R_GRN, 8, 0x0C3010, 0x30A040, 0xC0FF90);
    pal_cycle(0);
}

/* the far layer's colours, per level */
void pal_backdrop(int level) {
    if (level == 1) {
        ramp3(R_BACK, 16, 0x08040A, 0x2C1418, 0x6C3020);     /* the wall: red, the ovens' glow */
        ramp3(R_BACK + 16, 16, 0x100404, 0x802808, 0xFFB040); /* the windows: fire outside */
    } else {
        ramp3(R_BACK, 16, 0x06060E, 0x1C2034, 0x44506C);     /* the wall: night blue */
        ramp3(R_BACK + 16, 16, 0x040814, 0x1C3460, 0x8CB4E0); /* the windows: night sky */
    }
}

void pal_cycle(int t) {
    static const unsigned belt[4] = {0x2C2C34, 0x2C2C34, 0x5C5C68, 0x9C9CA8};
    for (int i = 0; i < 4; i++) setpal(CY_BELT + i, belt[(i + t / 4) & 3]);
    static const unsigned melt[8] = {0xFF6010, 0xFF8820, 0xFFB030, 0xFFE070, 0xFFF0B0, 0xFFC040, 0xFF9020, 0xF07018};
    for (int i = 0; i < 8; i++) setpal(CY_MELT + i, melt[(i + t / 5) & 7]);
    const int n = (t / 30) & 1;
    setpal(CY_NEON, n ? 0x40FF60 : 0x20A040);
    setpal(CY_LED, (t / 15) & 1 ? 0xFF3020 : 0x501010);
    setpal(CY_LED + 1, (t / 15) & 1 ? 0x30FF40 : 0x105010);
    /* a glint that runs over the parts */
    const int g = t % 90;
    setpal(CY_LED + 2, g < 6 ? 0xFFFFFF : 0xFFFFB0);
    /* the lamps: steady, with a stutter now and then */
    const int fl = t % 400;
    setpal(CY_LED + 3, (fl > 300 && fl < 340 && (fl * 7 % 5) < 2) ? 0x605840 : 0xFFFFB0);
}

void pal_fade(int level) {
    fade_lv = level < 0 ? 0 : level > 256 ? 256 : level;
    for (int i = 0; i < 256; i++) apply(i);
}
void pal_flash(int amount) {
    if (amount == flash_lv) return;
    flash_lv = amount;
    for (int i = 0; i < 256; i++) apply(i);
}

/* ---- pictures ---- */
img_t img_new(int w, int h) {
    img_t a;
    a.w = (short)w, a.h = (short)h, a.px = calloc((size_t)(w * h), 1);
    return a;
}
img_t img_art(const char *const *rows, int h) {
    int w = 0;
    for (int y = 0; y < h; y++) {
        const int n = (int)strlen(rows[y]);
        if (n > w) w = n;
    }
    img_t a = img_new(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; rows[y][x]; x++) a.px[y * w + x] = (u8)pc(rows[y][x]);
    return a;
}
img_t img_flip(img_t a) {
    img_t b = img_new(a.w, a.h);
    for (int y = 0; y < a.h; y++)
        for (int x = 0; x < a.w; x++) b.px[y * a.w + x] = a.px[y * a.w + a.w - 1 - x];
    return b;
}
img_t img_white(img_t a, int c) {
    img_t b = img_new(a.w, a.h);
    for (int i = 0; i < a.w * a.h; i++) b.px[i] = a.px[i] ? (u8)c : 0;
    return b;
}
void img_draw(const img_t *im, int x, int y) {
    if (x >= SW || y >= SH || x + im->w <= 0 || y + im->h <= 0) return;
    fk_gfx_blit(x, y, im->w, im->h, im->px, im->w, 0);
}
/* rows y0..y0+n-1 of it, at y */
void img_draw_rows(const img_t *im, int x, int y, int y0, int n) {
    if (y0 < 0) n += y0, y -= y0, y0 = 0;
    if (y0 + n > im->h) n = im->h - y0;
    if (n > 0) fk_gfx_blit(x, y, im->w, n, im->px + y0 * im->w, im->w, 0);
}

/* ---- the font ----
 * The game's own: bold (two-pixel stems), proportional, 7 rows high, a
 * pixel between letters; the figures all one width, so numbers keep still.
 * Small letters are drawn as capitals, but for x (as in x3). */
typedef struct { char ch; u8 w; u8 rows[7]; } glyph_t;
static const glyph_t font[] = {
    {' ', 3, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
    {'A', 6, {0x1E, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x33}},
    {'B', 6, {0x3E, 0x33, 0x33, 0x3E, 0x33, 0x33, 0x3E}},
    {'C', 6, {0x1E, 0x33, 0x30, 0x30, 0x30, 0x33, 0x1E}},
    {'D', 6, {0x3C, 0x36, 0x33, 0x33, 0x33, 0x36, 0x3C}},
    {'E', 5, {0x1F, 0x18, 0x18, 0x1E, 0x18, 0x18, 0x1F}},
    {'F', 5, {0x1F, 0x18, 0x18, 0x1E, 0x18, 0x18, 0x18}},
    {'G', 6, {0x1E, 0x33, 0x30, 0x37, 0x33, 0x33, 0x1F}},
    {'H', 6, {0x33, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x33}},
    {'I', 2, {0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03}},
    {'J', 5, {0x03, 0x03, 0x03, 0x03, 0x03, 0x1B, 0x0E}},
    {'K', 6, {0x33, 0x36, 0x3C, 0x38, 0x3C, 0x36, 0x33}},
    {'L', 5, {0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x1F}},
    {'M', 7, {0x63, 0x77, 0x7F, 0x6B, 0x63, 0x63, 0x63}},
    {'N', 6, {0x33, 0x3B, 0x3F, 0x37, 0x33, 0x33, 0x33}},
    {'O', 6, {0x1E, 0x33, 0x33, 0x33, 0x33, 0x33, 0x1E}},
    {'P', 6, {0x3E, 0x33, 0x33, 0x3E, 0x30, 0x30, 0x30}},
    {'Q', 6, {0x1E, 0x33, 0x33, 0x33, 0x37, 0x33, 0x1D}},
    {'R', 6, {0x3E, 0x33, 0x33, 0x3E, 0x36, 0x33, 0x33}},
    {'S', 6, {0x1E, 0x33, 0x30, 0x1E, 0x03, 0x33, 0x1E}},
    {'T', 6, {0x3F, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C}},
    {'U', 6, {0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x1E}},
    {'V', 6, {0x33, 0x33, 0x33, 0x33, 0x33, 0x1E, 0x0C}},
    {'W', 7, {0x63, 0x63, 0x63, 0x6B, 0x7F, 0x77, 0x63}},
    {'X', 6, {0x33, 0x33, 0x1E, 0x0C, 0x1E, 0x33, 0x33}},
    {'Y', 6, {0x33, 0x33, 0x33, 0x1E, 0x0C, 0x0C, 0x0C}},
    {'Z', 6, {0x3F, 0x03, 0x06, 0x0C, 0x18, 0x30, 0x3F}},
    {'0', 6, {0x1E, 0x33, 0x37, 0x3F, 0x3B, 0x33, 0x1E}},
    {'1', 6, {0x0C, 0x1C, 0x3C, 0x0C, 0x0C, 0x0C, 0x3F}},
    {'2', 6, {0x1E, 0x33, 0x03, 0x0E, 0x18, 0x30, 0x3F}},
    {'3', 6, {0x1E, 0x33, 0x03, 0x0E, 0x03, 0x33, 0x1E}},
    {'4', 6, {0x06, 0x0E, 0x16, 0x26, 0x3F, 0x06, 0x06}},
    {'5', 6, {0x3F, 0x30, 0x3E, 0x03, 0x03, 0x33, 0x1E}},
    {'6', 6, {0x1E, 0x30, 0x30, 0x3E, 0x33, 0x33, 0x1E}},
    {'7', 6, {0x3F, 0x03, 0x06, 0x0C, 0x18, 0x18, 0x18}},
    {'8', 6, {0x1E, 0x33, 0x33, 0x1E, 0x33, 0x33, 0x1E}},
    {'9', 6, {0x1E, 0x33, 0x33, 0x1F, 0x03, 0x03, 0x1E}},
    {'.', 2, {0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x03}},
    {',', 2, {0x00, 0x00, 0x00, 0x00, 0x03, 0x03, 0x02}},
    {'!', 2, {0x03, 0x03, 0x03, 0x03, 0x03, 0x00, 0x03}},
    {'?', 6, {0x1E, 0x33, 0x03, 0x0E, 0x0C, 0x00, 0x0C}},
    {'-', 4, {0x00, 0x00, 0x00, 0x0F, 0x00, 0x00, 0x00}},
    {'+', 6, {0x00, 0x0C, 0x0C, 0x3F, 0x0C, 0x0C, 0x00}},
    {':', 2, {0x00, 0x03, 0x03, 0x00, 0x03, 0x03, 0x00}},
    {'\'', 2, {0x03, 0x03, 0x02, 0x00, 0x00, 0x00, 0x00}},
    {'/', 5, {0x03, 0x03, 0x06, 0x06, 0x0C, 0x18, 0x18}},
    {'(', 3, {0x03, 0x06, 0x06, 0x06, 0x06, 0x06, 0x03}},
    {')', 3, {0x06, 0x03, 0x03, 0x03, 0x03, 0x03, 0x06}},
    {'%', 6, {0x31, 0x33, 0x06, 0x0C, 0x18, 0x33, 0x23}},
    {'x', 5, {0x00, 0x00, 0x1B, 0x0E, 0x0E, 0x1B, 0x00}},
    {'"', 5, {0x1B, 0x1B, 0x00, 0x00, 0x00, 0x00, 0x00}},
    {'=', 5, {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00}},
    {'>', 5, {0x18, 0x0C, 0x06, 0x03, 0x06, 0x0C, 0x18}},
    {'<', 5, {0x03, 0x06, 0x0C, 0x18, 0x0C, 0x06, 0x03}},
    {'*', 5, {0x0A, 0x04, 0x1F, 0x04, 0x0A, 0x00, 0x00}},
    {'#', 7, {0x36, 0x7F, 0x36, 0x36, 0x7F, 0x36, 0x00}},
    {'@', 7, {0x36, 0x7F, 0x7F, 0x7F, 0x3E, 0x1C, 0x08}},
    {0, 0, {0}},
};
static const glyph_t *glyph(int ch) {
    static const glyph_t *ix[128];
    static int built;
    if (!built) {
        for (int i = 0; font[i].ch; i++) ix[(u8)font[i].ch] = &font[i];
        built = 1;
    }
    if (ch >= 'a' && ch <= 'z' && ch != 'x') ch -= 32;
    return ch > 0 && ch < 128 && ix[ch] ? ix[ch] : ix[' '];
}
static int raw_w(const char *s) {   /* unscaled, with the gaps */
    int w = 0;
    for (; *s; s++) w += glyph((u8)*s)->w + 1;
    return w ? w - 1 : 0;
}
int text_w(const char *s, int scale) { return raw_w(s) * scale; }
static void text_raw(int x, int y, const char *s, int c, int sc) {
    for (; *s; s++) {
        const glyph_t *g = glyph((u8)*s);
        for (int r = 0; r < 7; r++)
            for (int i = 0; i < g->w;) {
                if (!(g->rows[r] >> (g->w - 1 - i) & 1)) { i++; continue; }
                int j = i;
                while (j < g->w && (g->rows[r] >> (g->w - 1 - j) & 1)) j++;
                fk_gfx_fill(x + i * sc, y + r * sc, (j - i) * sc, sc, c);
                i = j;
            }
        x += (g->w + 1) * sc;
    }
}
/* Lines of text are kept as pictures, made once: one blit draws a line where
 * drawing it glyph by glyph takes a fill for every run of pixels (TinyCC's
 * loops, the firmware's calls: a text-heavy screen would miss frames). */
#define NTC 64
static struct { char s[56]; int c, shadow, scale; unsigned hash, used; img_t im; } tc[NTC];
static unsigned tc_clock;
/* the glyphs into a picture at (x0, y0), sx by sy a pixel, in col */
static void glyphs_into(img_t *a, const char *s, int x0, int y0, int sx, int sy, int col) {
    for (; *s; s++) {
        const glyph_t *g = glyph((u8)*s);
        for (int r = 0; r < 7 * sy; r++)
            for (int i = 0; i < g->w * sx; i++)
                if (g->rows[r / sy] >> (g->w - 1 - i / sx) & 1) {
                    const int x = x0 + i, y = y0 + r;
                    if (x >= 0 && y >= 0 && x < a->w && y < a->h) a->px[y * a->w + x] = (u8)col;
                }
        x0 += (g->w + 1) * sx;
    }
}
static const img_t *text_cached(const char *s, int c, int shadow, int scale) {
    const int n = (int)strlen(s);
    if (n == 0 || n >= 56) return NULL;
    unsigned h = (unsigned)(c * 31 + shadow * 7 + scale);
    for (const char *p = s; *p; p++) h = h * 33u + (u8)*p;
    int lru = 0;
    for (int i = 0; i < NTC; i++) {
        if (tc[i].im.px && tc[i].hash == h && tc[i].c == c && tc[i].shadow == shadow && tc[i].scale == scale && !strcmp(tc[i].s, s)) {
            tc[i].used = ++tc_clock;
            return &tc[i].im;
        }
        if (tc[i].used < tc[lru].used) lru = i;
    }
    free(tc[lru].im.px);
    img_t a = img_new(text_w(s, scale) + scale, 8 * scale);
    if (shadow >= 0) glyphs_into(&a, s, scale, scale, scale, scale, shadow);
    glyphs_into(&a, s, 0, 0, scale, scale, c);
    memcpy(tc[lru].s, s, (size_t)n + 1);
    tc[lru].c = c, tc[lru].shadow = shadow, tc[lru].scale = scale, tc[lru].hash = h, tc[lru].used = ++tc_clock, tc[lru].im = a;
    return &tc[lru].im;
}
void text_draw(int x, int y, const char *s, int c, int shadow, int scale) {
    const img_t *im = text_cached(s, c, shadow, scale);
    if (im) { img_draw(im, x, y); return; }
    if (shadow >= 0) text_raw(x + scale, y + scale, s, shadow, scale);
    text_raw(x, y, s, c, scale);
}
void text_center(int y, const char *s, int c, int shadow, int scale) {
    text_draw((SW - text_w(s, scale)) / 2, y, s, c, shadow, scale);
}
/* big lettering, sx by sy a pixel: a gradient down it (c .. c+7 of a ramp,
 * or c alone when outline < 0), a dark outline */
img_t text_img2(const char *s, int sx, int sy, int c, int outline) {
    const int w = raw_w(s) * sx + 4, h = 7 * sy + 4;
    img_t a = img_new(w, h);
    glyphs_into(&a, s, 2, 2, sx, sy, 1);
    for (int y = 0; y < h; y++)   /* the colours: a ramp down the letters */
        for (int x = 0; x < w; x++)
            if (a.px[y * w + x]) a.px[y * w + x] = (u8)(outline >= 0 ? c + 7 - (y - 2) * 8 / (7 * sy) : c);
    if (outline >= 0) {   /* the outline, a little heavier to the right */
        u8 *o = calloc((size_t)(w * h), 1);
        for (int y = 0; y < h; y++)
            for (int x2 = 0; x2 < w; x2++) {
                if (a.px[y * w + x2]) continue;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 2; dx++) {
                        const int yy = y + dy, xx = x2 + dx;
                        if (yy >= 0 && yy < h && xx >= 0 && xx < w && a.px[yy * w + xx] && a.px[yy * w + xx] != (u8)outline)
                            o[y * w + x2] = 1;
                    }
            }
        for (int i = 0; i < w * h; i++)
            if (o[i]) a.px[i] = (u8)outline;
        free(o);
    }
    return a;
}
img_t text_img(const char *s, int scale, int c, int outline) { return text_img2(s, scale, scale, c, outline); }

/* ---- the tiles ---- */
img_t tile[NTILE];
u8 tile_solid[NTILE];
u8 tile_opaque[NTILE];

static unsigned seed = 12345;
static int noise(int n) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 16) % (unsigned)n); }
static u8 *T;   /* the tile being made */
static void P(int x, int y, int c) { if (x >= 0 && y >= 0 && x < 16 && y < 16) T[y * 16 + x] = (u8)c; }
static void FILL(int x, int y, int w, int h, int c) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) P(i, j, c);
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static img_t *mk(int ch, int solid) {
    tile[ch] = img_new(16, 16);
    tile_solid[ch] = (u8)solid;
    T = tile[ch].px;
    return &tile[ch];
}
static void done(int ch) {
    int op = 1;
    for (int i = 0; i < 256; i++)
        if (!tile[ch].px[i]) op = 0;
    tile_opaque[ch] = (u8)op;
}

/* bricks: 8x4, offset every other row; dark = the back wall */
static void bricks(int ch, int dark, int top) {
    mk(ch, dark ? 0 : 1);
    const int base = dark ? R_BRICK : R_BRICK + 2;
    for (int r = 0; r < 4; r++) {
        const int off = (r & 1) * 4;
        for (int b = -1; b < 2; b++) {
            const int x0 = b * 8 + off, sh = noise(3) - 1;
            for (int y = 0; y < 4; y++)
                for (int x = 0; x < 8; x++) {
                    int c = base + 2 + sh;
                    if (y == 3 || x == 7) c = base;                  /* the mortar */
                    else if (y == 0 || x == 0) c = base + 3 + sh;    /* lit edges */
                    else if (noise(9) == 0) c = base + 1 + sh;
                    if (dark) c = clampi(c, R_BRICK, R_BRICK + 3);
                    P(x0 + x, r * 4 + y, clampi(c, R_BRICK, R_BRICK + 7));
                }
        }
    }
    if (top) {
        FILL(0, 0, 16, 1, R_BRICK + 7);
        FILL(0, 1, 16, 1, R_BRICK + 5);
    }
    done(ch);
}

static void concrete(int ch, int top) {
    mk(ch, 1);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) P(x, y, R_CONC + 3 + (noise(5) == 0) - (noise(7) == 0));
    for (int i = 0; i < 3; i++) P(noise(16), noise(16), R_CONC + 1);
    FILL(0, 15, 16, 1, R_CONC + 1);
    FILL(15, 0, 1, 16, R_CONC + 2);
    if (top) {
        FILL(0, 0, 16, 2, R_CONC + 6);
        FILL(0, 2, 16, 1, R_CONC + 5);
        FILL(0, 3, 16, 1, R_CONC + 2);
        for (int x = 0; x < 16; x += 4) P(x + noise(3), 0, R_CONC + 7);
    } else FILL(0, 0, 16, 1, R_CONC + 4);
    done(ch);
}

static void steel(int ch) {
    mk(ch, 1);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) P(x, y, R_STEEL + 3 + ((x + y) % 11 == 0) + ((x + y) % 11 == 1));
    FILL(0, 0, 16, 1, R_STEEL + 6), FILL(0, 0, 1, 16, R_STEEL + 5);
    FILL(0, 15, 16, 1, R_STEEL + 1), FILL(15, 0, 1, 16, R_STEEL + 1);
    static const int rx[4] = {3, 12, 3, 12}, ry[4] = {3, 3, 12, 12};
    for (int i = 0; i < 4; i++) P(rx[i], ry[i], R_STEEL + 7), P(rx[i] + 1, ry[i] + 1, R_STEEL + 0), P(rx[i] + 1, ry[i], R_STEEL + 2);
    done(ch);
}

static void girder(int ch) {
    mk(ch, 2);
    FILL(0, 0, 16, 1, R_STEEL + 7);
    FILL(0, 1, 16, 2, R_STEEL + 5);
    FILL(0, 3, 16, 1, R_STEEL + 2);
    FILL(0, 12, 16, 1, R_STEEL + 4);
    FILL(0, 13, 16, 2, R_STEEL + 2);
    FILL(0, 15, 16, 1, R_STEEL + 1);
    for (int i = 0; i < 8; i++) {   /* the bracing: a V */
        P(i, 4 + i, R_STEEL + 4), P(i + 1, 4 + i, R_STEEL + 2);
        P(15 - i, 4 + i, R_STEEL + 4), P(14 - i, 4 + i, R_STEEL + 2);
    }
    P(4, 1, R_STEEL + 7), P(12, 1, R_STEEL + 7);
    done(ch);
}

static void crate(int ch) {
    mk(ch, 1);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) P(x, y, R_WOOD + 4 + ((y % 5) == 0 ? -1 : 0) + (noise(6) == 0));
    for (int i = 2; i < 14; i++) P(i, i, R_WOOD + 6), P(i + 1, i, R_WOOD + 2);   /* the brace */
    FILL(0, 0, 16, 2, R_WOOD + 6), FILL(0, 14, 16, 2, R_WOOD + 3);
    FILL(0, 0, 2, 16, R_WOOD + 5), FILL(14, 0, 2, 16, R_WOOD + 3);
    FILL(0, 0, 16, 1, R_WOOD + 7), FILL(0, 15, 16, 1, R_WOOD + 1), FILL(15, 0, 1, 16, R_WOOD + 1);
    P(1, 1, pc('g')), P(14, 1, pc('g')), P(1, 14, pc('g')), P(14, 14, pc('g'));
    done(ch);
}

static void carton(int ch) {
    mk(ch, 1);
    const int a = pc('q'), b = pc('x'), d = pc('X');
    FILL(0, 0, 16, 16, a);
    FILL(0, 0, 16, 1, pc('t')), FILL(0, 15, 16, 1, d), FILL(15, 0, 1, 16, b), FILL(0, 0, 1, 16, pc('t'));
    FILL(6, 0, 4, 16, pc('T'));                              /* the tape */
    FILL(2, 9, 3, 4, pc('w')), P(3, 10, pc('r')), P(3, 11, pc('r'));   /* the label */
    FILL(11, 3, 3, 2, b);
    done(ch);
}

static void hazard(int ch) {
    mk(ch, 1);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) P(x, y, ((x + y) / 4) & 1 ? pc('k') : pc('y'));
    FILL(0, 0, 16, 1, pc('a')), FILL(0, 15, 16, 1, pc('d')), FILL(15, 0, 1, 16, pc('d'));
    done(ch);
}

static void conveyor(int ch, int dir) {
    mk(ch, dir < 0 ? 4 : 5);
    FILL(0, 0, 16, 16, R_STEEL + 1);
    for (int x = 0; x < 16; x++) {   /* the belt: stripes of the turning colours */
        const int k = dir < 0 ? x / 2 : 15 - x / 2 + 16;
        P(x, 0, CY_BELT + (k & 3));
        P(x, 1, CY_BELT + ((k + 1) & 3));
        P(x, 2, R_STEEL + 0);
        P(x, 13, CY_BELT + ((k + 2) & 3));
        P(x, 14, R_STEEL + 0);
    }
    for (int r = 0; r < 2; r++) {    /* two rollers */
        const int cx = 4 + r * 8, cy = 7;
        for (int y = -4; y <= 4; y++)
            for (int x = -4; x <= 4; x++) {
                const int d = x * x + y * y;
                if (d <= 16) P(cx + x, cy + y, d <= 3 ? R_STEEL + 7 : d <= 9 ? R_STEEL + 4 : R_STEEL + 2);
            }
        P(cx, cy, pc('k'));
    }
    FILL(0, 15, 16, 1, pc('k'));
    done(ch);
}

static void melt(int ch, int surface) {   /* waves that tile both ways; the colours turn */
    mk(ch, 3);
    const float k = 6.2831853f / 16;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const float v = 3.5f + 2.2f * sinf(k * (x + 2 * y)) + 1.4f * sinf(k * (2 * x - y) + 1.0f);
            int c = CY_MELT + clampi((int)v, 0, 7);
            if (surface) {
                const float top = 2.5f + 1.5f * sinf(k * x);
                if (y < top - 1) c = 0;
                else if (y < top) c = pc('a');
                else if (y < top + 1.5f) c = CY_MELT + 4;
            }
            P(x, y, c);
        }
    done(ch);
}

static void spikes(int ch) {
    mk(ch, 3);
    FILL(0, 11, 16, 5, pc('k'));
    FILL(0, 11, 16, 1, pc('D'));
    for (int x = 1; x < 16; x += 4) {
        FILL(x, 2, 2, 9, pc('u'));
        P(x, 2, pc('a')), P(x, 3, pc('a')), P(x + 1, 10, pc('Y')), P(x + 1, 9, pc('Y'));
        P(x, 1, pc('Y')), P(x + 1, 1, pc('Y'));
        FILL(x - 1, 12, 4, 3, pc('d'));
    }
    done(ch);
}

static void pipe_v(int ch) {
    mk(ch, 0);
    static const int sh[8] = {1, 3, 5, 6, 5, 4, 2, 1};
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 8; x++) P(4 + x, y, R_STEEL + sh[x]);
    FILL(3, 6, 10, 3, R_STEEL + 2), FILL(3, 6, 10, 1, R_STEEL + 6);   /* a flange */
    done(ch);
}
static void pipe_h(int ch) {
    mk(ch, 0);
    static const int sh[8] = {6, 6, 5, 4, 3, 2, 1, 1};
    for (int x = 0; x < 16; x++)
        for (int y = 0; y < 8; y++) P(x, 4 + y, R_STEEL + sh[y]);
    FILL(6, 3, 3, 10, R_STEEL + 2), FILL(6, 3, 1, 10, R_STEEL + 6);
    done(ch);
}
static void chain(int ch) {
    mk(ch, 0);
    for (int y = 0; y < 16; y += 4) {
        P(7, y, R_STEEL + 5), P(8, y, R_STEEL + 5), P(6, y + 1, R_STEEL + 4), P(9, y + 1, R_STEEL + 2);
        P(7, y + 2, R_STEEL + 3), P(8, y + 2, R_STEEL + 3), P(7, y + 3, R_STEEL + 6);
    }
    done(ch);
}
static void lamp(int ch) {
    mk(ch, 0);
    FILL(7, 0, 2, 6, R_STEEL + 3);
    for (int y = 0; y < 5; y++) FILL(7 - y - 2, 6 + y, 4 + 2 * (y + 2), 1, y == 0 ? R_STEEL + 6 : R_STEEL + 4 - (y > 2));
    FILL(1, 11, 14, 1, R_STEEL + 1);
    FILL(5, 12, 6, 2, CY_LED + 3), FILL(6, 14, 4, 1, pc('y'));
    done(ch);
}
static void shelf(int ch) {   /* a rack of component reels */
    mk(ch, 0);
    FILL(0, 0, 1, 16, R_STEEL + 4), FILL(15, 0, 1, 16, R_STEEL + 2);
    FILL(0, 7, 16, 1, R_STEEL + 5), FILL(0, 15, 16, 1, R_STEEL + 5);
    static const char reel[3] = {'b', 'k', 'W'};
    for (int r = 0; r < 2; r++)
        for (int i = 0; i < 3; i++) {
            const int x = 2 + i * 4, c = pc(reel[(i + r) % 3]);
            FILL(x, r * 8 + 1, 3, 6, c);
            P(x + 1, r * 8 + 3, pc('g')), P(x + 1, r * 8 + 4, pc('g'));
            P(x, r * 8 + 1, c == pc('k') ? pc('G') : pc('w'));
        }
    done(ch);
}
static void nozopa(int ch) {   /* a sign: a Z0PA board crossed out */
    mk(ch, 0);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const int d = (x * 2 - 15) * (x * 2 - 15) + (y * 2 - 15) * (y * 2 - 15);
            if (d <= 225) P(x, y, d >= 140 ? pc('r') : pc('w'));
        }
    FILL(4, 6, 8, 5, pc('e')), FILL(5, 7, 2, 2, pc('k')), P(9, 7, pc('u')), P(10, 9, pc('u'));
    for (int i = 0; i < 11; i++) P(3 + i, 3 + i, pc('r')), P(4 + i, 3 + i, pc('r'));
    done(ch);
}
static void arrow(int ch) {   /* the exit's green arrow */
    mk(ch, 0);
    FILL(1, 3, 14, 10, pc('E')), FILL(1, 3, 14, 1, pc('e'));
    FILL(3, 7, 6, 2, CY_NEON);
    for (int i = 0; i < 4; i++) FILL(9 + i, 4 + i, 1, 8 - 2 * i, CY_NEON);
    done(ch);
}
static void vent(int ch) {
    mk(ch, 0);
    FILL(1, 2, 14, 12, R_STEEL + 1);
    for (int y = 4; y < 13; y += 3) FILL(2, y, 12, 1, R_STEEL + 4);
    FILL(1, 2, 14, 1, R_STEEL + 5), FILL(1, 13, 14, 1, R_STEEL + 0);
    done(ch);
}
static void scaffold(int ch) {   /* light poles behind */
    mk(ch, 0);
    FILL(2, 0, 2, 16, R_BACK + 9), FILL(12, 0, 2, 16, R_BACK + 9);
    FILL(0, 6, 16, 2, R_BACK + 10);
    for (int i = 0; i < 6; i++) P(4 + i * 8 / 6 + 1, 8 + i, R_BACK + 8);
    done(ch);
}
static void window_t(int ch) {   /* a lit office window */
    mk(ch, 0);
    FILL(1, 1, 14, 14, R_STEEL + 1);
    FILL(2, 2, 12, 12, pc('y'));
    FILL(2, 9, 12, 5, pc('F'));
    FILL(7, 2, 2, 12, R_STEEL + 1), FILL(2, 7, 12, 2, R_STEEL + 1);
    P(3, 3, pc('a')), P(4, 3, pc('a')), P(3, 4, pc('a'));
    done(ch);
}
static void ledpanel(int ch) {   /* a machine's panel with blinking lights */
    mk(ch, 1);
    FILL(0, 0, 16, 16, pc('d'));
    FILL(0, 0, 16, 1, pc('G')), FILL(0, 15, 16, 1, pc('k'));
    FILL(2, 2, 12, 5, pc('k')), FILL(3, 3, 6, 1, pc('v')), FILL(3, 5, 9, 1, pc('V'));
    P(3, 10, CY_LED), P(6, 10, CY_LED + 1), P(9, 10, CY_LED), P(12, 10, CY_LED + 1);
    FILL(3, 12, 10, 2, pc('D'));
    done(ch);
}

/* the factory's Chinese touches: a paper lantern, and 工 厂 (factory) on red banners */
static const char *const lantern_art[16] = {
    ".......gg.......", ".......gg.......", ".....kYYYYk.....", "....krrrrrrk....",
    "...krrwrRrrRk...", "..krrwrrRrrrRk..", "..krrrrrRrrrRk..", "..krRrrrRrrRRk..",
    "..krrrrrRrrrRk..", "...krrrrRrrRk...", "....krrrrrRk....", ".....kYYYYk.....",
    ".......yy.......", "......yYYy......", "......yYYy......", ".......yy.......",
};
static const char *const gong_art[16] = {
    ".YYYYYYYYYYYYYY.", ".YrrrrrrrrrrrrY.", ".YrrrrrrrrrrrrY.", ".YryyyyyyyyyyrY.",
    ".YrrrrryyrrrrrY.", ".YrrrrryyrrrrrY.", ".YrrrrryyrrrrrY.", ".YrrrrryyrrrrrY.",
    ".YrrrrryyrrrrrY.", ".YrrrrryyrrrrrY.", ".YrrrrryyrrrrrY.", ".YyyyyyyyyyyyyY.",
    ".YrrrrrrrrrrrrY.", ".YYYYYYYYYYYYYY.", "......Y..Y......", "......y..y......",
};
static const char *const chang_art[16] = {
    ".YYYYYYYYYYYYYY.",
    ".YrrrrrrrrrrrrY.",
    ".YrrrrrrrrrrrrY.",
    ".YryyyyyyyyyyyY.",
    ".YrryyrrrrrrrrY.",
    ".YrryyrrrrrrrrY.",
    ".YrryyrrrrrrrrY.",
    ".YrryyrrrrrrrrY.",
    ".YrryyrrrrrrrrY.",
    ".YrryyrrrrrrrrY.",
    ".YryyrrrrrrrrrY.",
    ".YryyrrrrrrrrrY.",
    ".YyyrrrrrrrrrrY.",
    ".YYYYYYYYYYYYYY.",
    "......Y..Y......",
    "......y..y......",
};
static void art_tile(int ch, const char *const *rows) {
    tile[ch] = img_art(rows, 16);
    tile_solid[ch] = 0;
    done(ch);
}

void tiles_init(void) {
    art_tile('y', lantern_art), art_tile('g', gong_art), art_tile('G', chang_art);
    bricks('#', 0, 0), bricks('#' + 128, 0, 1);
    bricks('.', 1, 0), bricks('.' + 128, 1, 0);
    concrete('%', 0), concrete('%' + 128, 1);
    steel('M'), steel('M' + 128);
    girder('='), girder('=' + 128);
    crate('B'), crate('B' + 128);
    carton('b'), carton('b' + 128);
    hazard('X'), hazard('X' + 128);
    conveyor('<', -1), conveyor('>', 1);
    melt('~', 1), melt('&', 0);
    spikes('^');
    pipe_v('|'), pipe_h('-'), chain(':'), lamp('L'), shelf('k'), nozopa('p'), arrow('a'), vent('v');
    scaffold('s'), window_t('w'), ledpanel('m'), ledpanel('m' + 128);
}

/* ---- SRAM ----
 * A program's heap is PSRAM, and reading pictures out of it every frame is
 * slow (it shares the cache with the code). The only SRAM a program has is
 * its stack: main() lends a block of it, and the far wall's rows and the
 * level's tiles live there. */
static u8 *pool;
static int pool_size, pool_used;
void sram_init(u8 *p, int size) { pool = p, pool_size = size; }

/* ---- the backdrop: a factory hall, 320 wide (it wraps), 256 high ----
 * Made as pixels, then kept as its different rows only (in SRAM): the wall is
 * mostly the same row again and again, so a hundred-odd rows make it, and one
 * fk_gfx_warp_h a frame draws it. The pillars nearer are a few rectangles. */
typedef struct { short x, y, w, h; u8 c; } rect_t;
static rect_t near_r[160];
static int near_n;
img_t backdrop, midlayer;   /* as pixels, for pictures of a whole level */
static u8 *rows_px;          /* the different rows, in the pool */
static short row_of[256];    /* the backdrop's row y is rows_px's row_of[y] */
static int nrows;
#define MAXROWS 96

static void bd_fill(int x, int y, int w, int h, int c) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            if (j >= 0 && j < backdrop.h) backdrop.px[j * 320 + ((i % 320) + 320) % 320] = (u8)c;
}
static void md_fill(int x, int y, int w, int h, int c) {
    if (near_n < 160) {
        rect_t *r = &near_r[near_n++];
        r->x = (short)x, r->y = (short)y, r->w = (short)w, r->h = (short)h, r->c = (u8)c;
    }
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            if (j >= 0 && j < midlayer.h) midlayer.px[j * 320 + ((i % 320) + 320) % 320] = (u8)c;
}

/* the far wall from row fy of it, shifted fx across, then the pillars shifted
 * nx; rows: how much of the screen */
static short dx_rows[SH], sy_rows[SH];
u8 backdrop_hidden[SH];   /* rows the tiles will cover whole: not drawn */
void backdrop_draw(int fx, int fy, int nx, int rows) {
    fx = ((fx % 320) + 320) % 320;
    for (int y = 0; y < SH; y++) {
        const int r = y + fy;
        sy_rows[y] = (short)(y < rows && r >= 0 && r < 256 && !backdrop_hidden[y] ? row_of[r] : -1);
        dx_rows[y] = (short)fx;
    }
    fk_gfx_warp_h(rows_px, 320, dx_rows, sy_rows, -1);
    nx = ((nx % 320) + 320) % 320;
    const int nrows_ = rows < VH ? rows : VH;
    for (int i = 0; i < near_n; i++) {
        const rect_t *r = &near_r[i];
        int y = r->y, h = r->h;
        if (y + h > nrows_) h = nrows_ - y;
        if (h <= 0) continue;
        int x = r->x - nx;
        if (x < -r->w) x += 320;
        fk_gfx_fill(x, y, r->w, h, r->c);
        if (x + r->w > 320) fk_gfx_fill(x - 320, y, r->w, h, r->c);
    }
}

/* the rows into the pool, each different one once */
static void keep_rows(void) {
    if (!rows_px) rows_px = pool + pool_used, pool_used += 320 * MAXROWS;
    nrows = 0;
    for (int y = 0; y < 256; y++) {
        const u8 *src = backdrop.px + y * 320;
        int k = 0;
        while (k < nrows && memcmp(rows_px + k * 320, src, 320)) k++;
        if (k == nrows) {
            if (nrows == MAXROWS) k = row_of[y - 1];   /* full: the row above stands in */
            else memcpy(rows_px + nrows * 320, src, 320), nrows++;
        }
        row_of[y] = (short)k;
    }
}
int backdrop_rows(void) { return nrows; }

void backdrop_init(int level) {
    pal_backdrop(level);
    if (!backdrop.px) backdrop = img_new(320, 256), midlayer = img_new(320, VH);
    near_n = 0;
    seed = 777u + (unsigned)level;
    const int B = R_BACK, Wn = R_BACK + 16;
    /* the wall: darker at the top, in bands, with vertical panels */
    for (int k = 0; k < 5; k++) bd_fill(0, k * 256 / 5, 320, (k + 1) * 256 / 5 - k * 256 / 5, B + 1 + k);
    for (int x = 0; x < 320; x += 40) bd_fill(x, 0, 1, 256, B + 0), bd_fill(x + 1, 0, 1, 256, B + 4);
    /* two big windows: bands of sky, stars (on a few rows) or sparks, a skyline */
    static const int star_rows[12] = {4, 9, 15, 22, 27, 33, 40, 46, 51, 57, 64, 70};
    for (int w = 0; w < 2; w++) {
        const int x0 = 30 + w * 160, y0 = 30, ww = 100, wh = 120;
        bd_fill(x0 - 4, y0 - 4, ww + 8, wh + 8, B + 0);
        for (int y = 0; y < wh; y++)
            bd_fill(x0, y0 + y, ww, 1, level == 1 ? Wn + 1 + y * 12 / wh : Wn + 2 + (wh - y) * 9 / wh);
        for (int i = 0; i < 12; i++)
            for (int k = 0; k < 5; k++) bd_fill(x0 + noise(ww), y0 + star_rows[i], 1, 1, level == 1 ? Wn + 14 : Wn + 15);
        if (level != 1 && w == 0) {   /* the moon */
            for (int y = -9; y <= 9; y++) {
                int hw = 0;
                while ((hw + 1) * (hw + 1) + y * y <= 81) hw++;
                bd_fill(x0 + 70 - hw, y0 + 24 + y, 2 * hw + 1, 1, Wn + 13);
                int iw = 0;
                while ((iw + 1) * (iw + 1) + y * y <= 60) iw++;
                if (y * y <= 60) bd_fill(x0 + 70 - iw, y0 + 24 + y, 2 * iw + 1, 1, Wn + 15);
            }
        }
        /* the city (or the furnaces) in silhouette: heights in fours, lit windows every fourth row */
        for (int x = 0; x < ww;) {
            int bw = 6 + noise(10);
            const int bh = (3 + noise(level == 1 ? 6 : 10)) * 4;
            if (x + bw > ww) bw = ww - x;
            bd_fill(x0 + x, y0 + wh - bh, bw, bh, B + 0);
            if (level != 1)
                for (int r = 2; r < bh - 2; r += 4)
                    for (int i = 1; i < bw - 1; i += 2)
                        if (noise(3) == 0) bd_fill(x0 + x + i, y0 + wh - bh + r, 1, 1, Wn + 13);
            if (level == 1 && noise(2)) bd_fill(x0 + x + bw / 2 - 1, y0 + wh - bh - 16, 3, 16, B + 0);   /* chimneys */
            x += bw + 1;
        }
        for (int i = 1; i < 4; i++) bd_fill(x0 + i * ww / 4 - 1, y0, 2, wh, B + 0);   /* the mullions */
        for (int i = 1; i < 4; i++) bd_fill(x0, y0 + i * wh / 4 - 1, ww, 2, B + 0);
        bd_fill(x0 - 4, y0 + wh + 4, ww + 8, 3, B + 6);                                 /* the sill */
    }
    /* the roof's truss */
    bd_fill(0, 0, 320, 6, B + 0), bd_fill(0, 6, 320, 1, B + 3);
    for (int x = 0; x < 320; x += 32)
        for (int i = 0; i < 4; i++) bd_fill(x + i * 4, 7 + i * 3, 4, 2, B + 0), bd_fill(x + 28 - i * 4, 7 + i * 3, 4, 2, B + 0);
    /* pipes across */
    for (int p = 0; p < 2; p++) {
        const int y = 170 + p * 26;
        bd_fill(0, y, 320, 1, B + 8), bd_fill(0, y + 1, 320, 4, B + 5), bd_fill(0, y + 5, 320, 1, B + 2);
        for (int x = 15 + p * 30; x < 320; x += 60) bd_fill(x, y - 1, 3, 8, B + 7);
    }
    /* machines at the floor, in shadow, all of a height */
    for (int x = 0; x < 300;) {
        int mw = 30 + noise(40);
        const int mh = 52;
        if (x + mw > 316) mw = 316 - x;
        bd_fill(x, 256 - mh, mw, 1, B + 5);
        bd_fill(x, 257 - mh, mw, mh - 1, B + 2);
        bd_fill(x + 4, 256 - mh + 6, mw - 8, 6, B + 1);
        bd_fill(x + mw - 8, 256 - mh + 16, 3, 3, Wn + 12 + noise(3));
        x += mw + 6 + noise(20);
    }
    keep_rows();
    /* the near layer: two pillars with bolts and caps */
    memset(midlayer.px, 0, 320 * VH);
    static const int sh[18] = {2, 4, 5, 6, 6, 6, 5, 5, 4, 4, 4, 3, 3, 3, 3, 2, 2, 1};
    for (int p = 0; p < 2; p++) {
        const int x0 = 60 + p * 160;
        for (int x = 0; x < 18;) {   /* the shading, in runs */
            int x1 = x + 1;
            while (x1 < 18 && sh[x1] == sh[x]) x1++;
            md_fill(x0 + x, 9, x1 - x, VH - 9, R_STEEL + sh[x] - 1);
            x = x1;
        }
        for (int y = 18; y < VH; y += 24) md_fill(x0 + 3, y, 12, 2, R_STEEL + 0), md_fill(x0 + 3, y + 2, 12, 1, R_STEEL + 5);
        md_fill(x0 - 3, 0, 24, 8, R_STEEL + 2), md_fill(x0 - 3, 8, 24, 1, R_STEEL + 0);
    }
}

/* the level's tiles into the pool: the ones its map uses */
void tiles_to_sram(const u8 *used) {
    static int base = -1;
    static u8 *home[NTILE];
    if (base < 0) base = pool_used;
    pool_used = base;
    for (int t = 0; t < NTILE; t++) {
        if (home[t]) tile[t].px = home[t], home[t] = NULL;   /* back to its PSRAM copy */
        if (!used[t] || !tile[t].px || pool_used + 256 > pool_size) continue;
        home[t] = tile[t].px;
        tile[t].px = pool + pool_used;
        memcpy(tile[t].px, home[t], 256);
        pool_used += 256;
    }
}
