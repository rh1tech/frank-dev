/* Dangerous Dev: the sprites, as pixel art (one letter a colour, gfx.c's
 * palette; '.' is transparent), and the ones made by code.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "game.h"

img_t spr[SP_N][2];
img_t spr_white[SP_N][2];
img_t dev_ghost[SP_DEV_DEAD][2][2];

/* ---- Dev: 28x32, facing right; frames are the standing one with rows swapped ---- */
static const char *const dev_stand[32] = {
    "..........kkkkk.............",
    ".........krrrrrkk...........",
    "........krwwrrrrrk..........",
    "........krwrrrrrrrk.........",
    "........krrrrrrrrrrkkkk.....",
    "........kRrrrrrrrrrrrrrk....",
    "........kkRRRRRRRRRRRRk.....",
    "........khhSSSSSSSSk........",
    "........khhsssswkssk........",
    "........khhsssswksssk.......",
    "........khSssssssssssk......",
    "........khSsssssssskk.......",
    ".........kSSsssRRssk........",
    "..........kSSssssskk........",
    "...........kkSSSSkk.........",
    "...........kSSSSk...........",
    ".........kkcccccckk.........",
    "........kcccwccccccck.......",
    "........kccwccccSsskkkkkkkk.",
    ".......kNnkcwcccSssggggggggk",
    "......kNnnnkkkknnnnGGGGGGGk.",
    "......kNnNkcccknnnnk........",
    ".......kkkkcccccckk.........",
    "........kCCCCCCCCCk.........",
    "........kjjjjjjjjjk.........",
    "........kjjjjjkjjjk.........",
    "........kjjjJkkjjjJk........",
    "........kjjjJk.kjjjJk.......",
    "........kjjJk..kjjjJk.......",
    "........kWWWk..kWWWWk.......",
    ".......kwWWWWk.kwWWWWk......",
    ".......kkkkkkk.kkkkkkk......",
};
static const char *const dev_legs[4][8] = {
    {
        "........kjjjjjjjjjk.........",
        ".......kjjjjkkjjjjjk........",
        "......kjjjJk.kjjjjjk........",
        ".....kjjjJk...kkjjjJk.......",
        "....kjjJk.......kjjjJk......",
        "...kWWWk........kWWWWk......",
        "..kwWWWk........kwWWWWWk....",
        "..kkkkk.........kkkkkkkk....",
    },
    {
        "........kjjjjjjjjjk.........",
        "........kjjjjjjjjjk.........",
        ".........kjjjJjjjk..........",
        ".........kjjJJjjjk..........",
        ".........kjjJkjjk...........",
        ".........kWWkWWWk...........",
        "........kwWWWWWWWk..........",
        "........kkkkkkkkkk..........",
    },
    {
        "........kJJJJjjjjjk.........",
        ".......kJJJJJkjjjjjk........",
        "......kJJJJk.kjjjjjk........",
        ".....kJJJJk...kkjjjjk.......",
        "....kJJJk.......kjjjjk......",
        "...kWWWk........kWWWWk......",
        "..kwWWWk........kwWWWWWk....",
        "..kkkkk.........kkkkkkkk....",
    },
    {
        "........kjjjjjjjjjk.........",
        "........kjjjjjjjjjk.........",
        ".........kjjjjjjjk..........",
        "..........kjjjjjk...........",
        "..........kjjjjk............",
        "..........kWWWWWk...........",
        ".........kwWWWWWWk..........",
        ".........kkkkkkkkk..........",
    },
};
static const char *const dev_jump_legs[8] = {
    "........kjjjjjjjjjk.........",
    ".......kjjjjjjjjjjjk........",
    "......kjjjJkkkkjjjjjk.......",
    ".....kWWWWk...kkjjjjJk......",
    ".....kwWWWk.....kjjjJk......",
    "......kkkk......kWWWWk......",
    "................kwWWWWWk....",
    "................kkkkkkkk....",
};
static const char *const dev_fall_legs[8] = {
    "........kjjjjjjjjjk.........",
    "........kjjjjjkjjjjk........",
    ".......kjjjJk.kjjjjJk.......",
    ".......kjjjJk..kjjjjJk......",
    "......kjjjJk....kjjjJk......",
    "......kWWWk.....kWWWWk......",
    ".....kwWWWk....kwWWWWWk.....",
    ".....kkkkk.....kkkkkkkk.....",
};
/* the shotgun aimed up, and pumped (rows 16..23) */
static const char *const dev_up_torso[8] = {
    ".........kkcccccck......kgk.",
    "........kcccwcccccck...kgGk.",
    "........kccwccccSssk.kggGk..",
    ".......kNnkcwcccSsskgggGk...",
    "......kNnnnkkkknnnnggGk.....",
    "......kNnNkcccknnnggk.......",
    ".......kkkkcccccckkk........",
    "........kCCCCCCCCCk.........",
};
static const char *const dev_pump_torso[8] = {
    ".........kkcccccckk.........",
    "........kcccwccccccck.......",
    "........kccwcccccccck..kkkk.",
    ".......kNnkcwcccckkkkggggGk.",
    "......kNnnnkkkSssnnnnGGGk...",
    "......kNnNkcccSssnnnnk......",
    ".......kkkkcccccckkkk.......",
    "........kCCCCCCCCCk.........",
};
static const char *const dev_duck_legs[4] = {
    ".......kjjjjjjjjjjjk........",
    "......kjjjjJkkkjjjjjk.......",
    ".....kwWWWWk...kwWWWWk......",
    ".....kkkkkkk...kkkkkkk......",
};

/* ---- the Z0PA fans: 24x32 ---- */
static const char *const zom_walk[32] = {
    "........................",
    "........................",
    ".......kk.kkk...........",
    "......khkkhhkk..........",
    ".....khhhhhhhhk.........",
    ".....khhhzzzzzzk........",
    ".....khhzzzzzzzzk.......",
    ".....khzzzzzwwzzk.......",
    ".....kzzzzzzwrzzzk......",
    ".....kZzzzzzzzzzzk......",
    "......kZzzzzzkkkzk......",
    "......kZzzzzkmmkk.......",
    ".......kZZzzzkkk........",
    "........kkZZZk..........",
    ".......keeeeekkkkkkkk...",
    "......keeeeeeeZzzzzzzk..",
    "......keleeeeekZzzzzzzk.",
    "......keleeyyykkkkkZkZk.",
    "......keeeeeyeek........",
    "......keeeeyeeek........",
    "......kEeeyyyeEk........",
    "......kEEeEEEEEk........",
    "......kXxxxxxxXk........",
    "......kxxxxkxxxk........",
    ".....kxxxk.kxxxk........",
    ".....kxxXk.kxxXk........",
    ".....kxXk...kxXk........",
    ".....kzZk...kzZk........",
    ".....kzZk...kzzk........",
    "....kzzZk...kzzZk.......",
    "...kzzzZk...kzzzZk......",
    "...kkkkkk...kkkkkk......",
};
static const char *const zom_legs[3][8] = {
    {
        "......kxxxxkxxxk........",
        "......kxxxk.kxxxk.......",
        ".....kxxXk...kxxXk......",
        ".....kxXk.....kxXk......",
        "....kzZk......kzZk......",
        "....kzZk.......kzzk.....",
        "...kzzZk.......kzzZk....",
        "..kkkkkk.......kkkkkk...",
    },
    {
        "......kxxxxxxxk.........",
        ".......kxxxxxk..........",
        ".......kxxXxxk..........",
        "........kxXxk...........",
        "........kzZzk...........",
        "........kzZzk...........",
        ".......kzzzZzk..........",
        ".......kkkkkkkk.........",
    },
    {
        "......kxxxxkxxxk........",
        ".....kxxxk..kxxk........",
        "....kxxXk...kxXk........",
        "....kxXk....kzZk........",
        "...kzZk.....kzZk........",
        "...kzZk.....kzzk........",
        "..kzzZk....kzzZk........",
        ".kkkkkk....kkkkkk.......",
    },
};
static const char *const zom_atk_arms[2][6] = {
    {
        ".......keeeeekk...kkk...",
        "......keeeeeeekkkkZzzk..",
        "......keleeeeekZzzzZk...",
        "......keleeyyykZzzkk....",
        "......keeeeeyeekkk......",
        "......keeeeyeeek........",
    },
    {
        ".......keeeeekk.........",
        "......keeeeeeekk........",
        "......keleeeeeeZkkk.....",
        "......keleeyyykZzzzkkk..",
        "......keeeeeyeekZzzzzzk.",
        "......keeeeyeeek.kkZkZk.",
    },
};
static const char *const zom_dead[32] = {
    "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "",
    "........................",
    "....................kk..",
    "..kkk.kkkkkkkkkkk..khhk.",
    ".kzzzkxxxxxxkeeeekkhzzhk",
    ".kzZzkxxxxxkeeyeeekzkzzk",
    "..kkkkxxXXxkeeeeeekzwrzk",
    "......kkkkkkkkkkkkkZzmzk",
    ".................kkkkkk.",
    "........................",
};
/* the thrower: a fan in a purple hoodie and glasses */
static const char *const fan_walk[32] = {
    "........................",
    "........................",
    "........................",
    ".......kkkkkk...........",
    "......kPpppppkk.........",
    ".....kPpppppppPk........",
    ".....kPpzzzzzzpk........",
    ".....kPzkkkzkkkzk.......",
    ".....kPzkwkkkwkk........",
    ".....kPzzkkzzkkzk.......",
    ".....kPzzzzzzzzzk.......",
    "......kPzzzzkkkk........",
    "......kPZzzzzzk.........",
    ".......kkZZZZkk.........",
    "......kpppppppppk.......",
    ".....kppppwppppppk......",
    ".....kpppwppppkzzk......",
    ".....kppppppppkzzk......",
    ".....kpPppppPpkkk.......",
    ".....kPPpppPPPk.........",
    ".....kPPPPPPPPk.........",
    "......kJJJJJJk..........",
    "......kjjjjjjjk.........",
    "......kjjjkjjjk.........",
    ".....kjjjk.kjjjk........",
    ".....kjjJk.kjjJk........",
    ".....kjJk...kjJk........",
    ".....kjJk...kjJk........",
    ".....kjJk...kjjk........",
    "....kWWWk...kWWWk.......",
    "...kwWWWk...kwWWWk......",
    "...kkkkkk...kkkkkk......",
};
static const char *const fan_legs[3][8] = {
    {
        ".....kjjjk.kjjjk........",
        "....kjjJk...kjjJk.......",
        "....kjJk.....kjJk.......",
        "...kjJk.......kjJk......",
        "...kjJk.......kjjk......",
        "..kWWWk.......kWWWk.....",
        ".kwWWWk.......kwWWWk....",
        ".kkkkkk.......kkkkkk....",
    },
    {
        "......kjjjjjk...........",
        "......kjjJjjk...........",
        ".......kjJjk............",
        ".......kjJjk............",
        ".......kjJjk............",
        ".......kWWWk............",
        "......kwWWWWk...........",
        "......kkkkkkk...........",
    },
    {
        ".....kJJJk.kjjjk........",
        "....kJJJk...kjjJk.......",
        "....kJJk.....kjJk.......",
        "...kJJk.......kjJk......",
        "...kJJk.......kjjk......",
        "..kWWWk.......kWWWk.....",
        ".kwWWWk.......kwWWWk....",
        ".kkkkkk.......kkkkkk....",
    },
};
/* arm up with a board (rows 0..19) */
static const char *const fan_throw1[20] = {
    "..............kkkkkkk...",
    ".............keeeueeek..",
    ".............keukkeueek.",
    "..............keeeeeekk.",
    "......kkkkkk...kkkkzk...",
    ".....kPpppppkk....kzzk..",
    ".....kPpppppppPk..kzk...",
    ".....kPpzzzzzzpk.kzzk...",
    ".....kPzkkkzkkkzkpzk....",
    ".....kPzkwkkkwkkkppk....",
    ".....kPzzkkzzkkzkppk....",
    ".....kPzzzzzzzzzkpk.....",
    "......kPzzzkkkkkpk......",
    "......kPZzzkmmkpk.......",
    ".......kkZZZkkkpk.......",
    "......kpppppppppk.......",
    ".....kppppwppppk........",
    ".....kpppwpppppk........",
    ".....kpPppppPpk.........",
    ".....kPPpppPPPk.........",
};
static const char *const fan_throw2[20] = {
    "........................",
    "........................",
    "........................",
    "........................",
    "........................",
    "......kkkkkk............",
    ".....kPpppppkk..........",
    ".....kPpppppppPk........",
    ".....kPpzzzzzzpk........",
    ".....kPzkkkzkkkzk.......",
    ".....kPzkwkkkwkk........",
    ".....kPzzkkzzkkzk.......",
    ".....kPzzzzzzzzzk.......",
    "......kPzzzkmmkk........",
    "......kPZzzzzzk.........",
    "......kpkkZZZkkkkkkkk...",
    ".....kppppppppppppzzzk..",
    ".....kpppwpppppkkkkzzk..",
    ".....kpPppppPpk....kk...",
    ".....kPPpppPPPk.........",
};
static const char *const fan_dead[32] = {
    "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "",
    "........................",
    "...................kkk..",
    "..kkk.kkkkkkkkkkk.kPppk.",
    ".kWWWkjjjjjjkpppppkzkzPk",
    ".kWWWkjjjjjkppppwpkzwkPk",
    "..kkkkJJJJJkppppppkzzzPk",
    "......kkkkkkkkkkkkkZmzk.",
    ".................kkkkk..",
    "........................",
};

/* ---- the Z0PA board's resident: 16x12, eyes and a grin ---- */
static const char *const poop[12] = {
    ".......kk.......",
    "......kqxk......",
    ".....kqxxk......",
    "....kkqxxXkk....",
    "...kqqqxxxxXk...",
    "...kqwwxxwwXk...",
    "..kkqwkxxwkXXk..",
    ".kqqqxxxxxxxXXk.",
    ".kqxkxxxxxxkXXk.",
    "kqqxxkkmmkkxxXXk",
    "kqxxxxkkkkxxxXXk",
    ".kkkkkkkkkkkkkk.",
};

/* ---- the parts: 16x16 ---- */
static const char *const it_res[16] = {
    "", "", "", "", "",
    "...kkkkkkkkkk...",
    "..kwntkwrttYwk..",
    "..ktntktrttYtk..",
    "ggktntktrttYtkgg",
    "..kTnTkTRTTYTk..",
    "...kkkkkkkkkk...",
    "", "", "", "", "",
};
static const char *const it_cap[16] = {
    "",
    "",
    ".....kkkkkk.....",
    "....kWWgWWgk....",
    "....kgWWgWWk....",
    "....kbwbbbWk....",
    "....kbwbbbWk....",
    "....kbwbbbWk....",
    "....kbwbbbWk....",
    "....kbwbbbWk....",
    "....kBbbbBWk....",
    "....kBBBBBgk....",
    ".....kkkkkk.....",
    "......g..g......",
    "......g..g......",
    ".........g......",
};
static const char *const it_cer[16] = {
    "", "", "",
    "......kkkk......",
    ".....kowook.....",
    "....kowoooOk....",
    "....kooooooOk...",
    "....kooooOOk....",
    ".....kOOOOk.....",
    "......kkkk......",
    "......g..g......",
    "......g..g......",
    "......g..g......",
    "......g..g......",
    "", "",
};
static const char *const it_led[16] = {
    "", "",
    "......kkkk......",
    ".....krwrrk.....",
    "....krwwrrRk....",
    "....krwrrrRk....",
    "....krrrrrRk....",
    "....krrrrRRk....",
    "...kRRRRRRRRk...",
    "...kkkkkkkkkk...",
    "......g..g......",
    "......g..g......",
    "......g..g......",
    "......g..g......",
    "......g.........",
    "",
};
static const char *const it_xtal[16] = {
    "", "", "",
    ".....kkkkkk.....",
    "....kWwwwwWk....",
    "...kWwWWWWWgk...",
    "...kWWWWWWWgk...",
    "...kWWWWWWWgk...",
    "...kWWWWWWWgk...",
    "...kgWWWWWggk...",
    "....kggggggk....",
    ".....kkkkkk.....",
    "......g..g......",
    "......g..g......",
    "......g..g......",
    "",
};
static const char *const it_dip[16] = {
    "", "", "",
    "....g.g.g.g.....",
    "....g.g.g.g.....",
    "..kkkkkkkkkkk...",
    "..kDDDDDDDDDk...",
    "..kdWddddddDk...",
    "..kddddddddDk...",
    "..kddddddddDk...",
    "..kkkkkkkkkkk...",
    "....g.g.g.g.....",
    "....g.g.g.g.....",
    "", "", "",
};
static const char *const it_rp[16] = {
    "",
    "..kkkkkkkkkkkk..",
    "..kDgDgDgDgDDk..",
    "..kgddddddddgk..",
    "..kDdddllldddk..",
    "..kgddimmiddgk..",
    "..kDdiiiiiidDk..",
    "..kgddiiiiddgk..",
    "..kDdddiidddDk..",
    "..kgddddddddgk..",
    "..kDdWdWWdWdDk..",
    "..kgDgDgDgDgDk..",
    "..kkkkkkkkkkkk..",
    "", "", "",
};
static const char *const it_psram[16] = {
    "", "", "", "",
    "....g.g.g.g.....",
    "...kkkkkkkkk....",
    "...kDDDDDDDk....",
    "...kdWdddddk....",
    "...kdcccccdk....",
    "...kkkkkkkkk....",
    "....g.g.g.g.....",
    "", "", "", "", "",
};
static const char *const it_hdmi[16] = {
    "", "", "", "",
    "..kkkkkkkkkkkk..",
    "..kWWWWWWWWWWk..",
    "..kWkkkkkkkkWk..",
    "..kWkuuuuuukWk..",
    "...kWkkkkkkWk...",
    "....kWWWWWWk....",
    ".....kkkkkk.....",
    "...g........g...",
    "", "", "", "",
};
static const char *const it_pcb[16] = {
    "", "", "",
    ".kkkkkkkkkkkkkk.",
    ".kupppPppppppuk.",
    ".kppkkkkpwwwppk.",
    ".kppkddkpwpppPk.",
    ".kppkkkkpwwpppk.",
    ".kpupupppwpppPk.",
    ".kppppppppppupk.",
    ".kuPPpPPPpPPPuk.",
    ".kkkkkkkkkkkkkk.",
    "", "", "", "",
};
static const char *const it_coffee[16] = {
    "", "", "", "",
    "................",
    "...kkkkkkkkk....",
    "...kWNNNNNNWk...",
    "...kwnnnnnnWkkk.",
    "...kwWWWWWWWkWk.",
    "...kwWWrWrWWkWk.",
    "...kwWWrrrWWkkk.",
    "...kwWWWrWWgk...",
    "....kWWWWWgk....",
    ".....kkkkkk.....",
    "", "",
};
static const char *const fx_flash[9] = {
    "....a.......",
    "..a.ya..a...",
    "...yffyya...",
    "ayffwwffya..",
    ".yfwwwwfFyaa",
    "ayffwwffya..",
    "...yffyya...",
    "..a.ya..a...",
    "....a.......",
};
static const char *const fx_flash_up[10] = {
    "......a..a",
    "...a.yy.a.",
    "....yffya.",
    "..ayfwwfya",
    "..yfwwwfy.",
    ".ayfwwffya",
    "..yffyya..",
    ".a.ya.a...",
    "...a......",
    "..........",
};
static const char *const hud_heart[8] = {
    ".kkk.kkk.",
    "krwrkrrrk",
    "krwrrrrRk",
    "krrrrrrRk",
    ".krrrrRk.",
    "..krrRk..",
    "...kRk...",
    "....k....",
};
static const char *const hud_heart0[8] = {
    ".kkk.kkk.",
    "kDDDkDDDk",
    "kDDDDDDdk",
    "kDDDDDDdk",
    ".kDDDDdk.",
    "..kDDdk..",
    "...kdk...",
    "....k....",
};
static const char *const hud_shell[8] = {
    "kkkk",
    "kuuk",
    "kuuk",
    "krrk",
    "krwk",
    "krrk",
    "kRRk",
    "kkkk",
};

/* a frame: rows of base, with rows from `at` replaced by patch */
static img_t compose(const char *const *base, int h, const char *const *patch, int at, int n, int shift) {
    const char *rows[40];
    for (int y = 0; y < h; y++) rows[y] = base[y];
    for (int i = 0; i < n; i++) rows[at + i] = patch[i];
    if (shift > 0) {   /* everything down by shift: a crouch */
        for (int y = h - 1; y >= shift; y--) rows[y] = rows[y - shift];
        for (int y = 0; y < shift; y++) rows[y] = "";
    }
    return img_art(rows, h);
}

static void set(int id, img_t a) {
    spr[id][0] = a, spr[id][1] = img_flip(a);
    spr_white[id][0] = img_white(spr[id][0], pc('w'));
    spr_white[id][1] = img_white(spr[id][1], pc('w'));
}

/* the Z0PA board: a green PCB with pads, a chip, Z0PA in silkscreen, and its resident */
static img_t zopa_frame(int f) {
    img_t a = img_new(32, 26);
    const int top = 14;
#define AP(x, y, c) (a.px[(y) * 32 + (x)] = (u8)(c))
    for (int y = top; y < 26; y++)
        for (int x = 0; x < 32; x++) {
            int c = pc('e');
            if (y == top || y == 25 || x == 0 || x == 31) c = pc('k');
            else if (y == top + 1) c = pc('l');
            else if (y == 24) c = pc('E');
            else if ((x * 7 + y * 3) % 23 == 0) c = pc('u');      /* vias */
            AP(x, y, c);
        }
    /* a chip, pads, traces */
    for (int y = top + 3; y < top + 9; y++)
        for (int x = 20; x < 28; x++) AP(x, y, y == top + 3 ? pc('D') : pc('d'));
    for (int x = 21; x < 28; x += 2) AP(x, top + 2, pc('W')), AP(x, top + 9, pc('W'));
    for (int x = 3; x < 18; x++) AP(x, top + 9, pc('E'));
    AP(3, top + 10, pc('u')), AP(17, top + 10, pc('u'));
    /* Z0PA, 3x5 letters */
    static const char *z0pa[5] = {"111.111.110.010", "001.101.101.101", "010.101.110.111", "100.101.100.101", "111.111.100.101"};
    for (int r = 0; r < 5; r++)
        for (int i = 0; z0pa[r][i]; i++)
            if (z0pa[r][i] == '1') AP(3 + i, top + 3 + r, pc('w'));
    /* the resident, squashed and stretched */
    img_t p = img_art(poop, 12);
    const float k = f == 0 ? 1.0f : f == 1 ? 0.84f : 1.12f;
    const int ph = (int)(12 * k + 0.5f), pw = (int)(16 / sqrtf(k) + 0.5f);
    for (int y = 0; y < ph; y++)
        for (int x = 0; x < pw; x++) {
            const int sx = x * 16 / pw, sy = y * 12 / ph;
            const int c = p.px[sy * 16 + sx];
            const int dx = 9 + 8 - pw / 2 + x, dy = top + 1 - ph + y;
            if (c && dy >= 0 && dx >= 0 && dx < 32) AP(dx, dy, c);
        }
    free(p.px);
#undef AP
    return a;
}
static img_t zopa_dead(void) {
    img_t a = img_new(32, 26);
    for (int y = 20; y < 26; y++)
        for (int x = 0; x < 32; x++) {
            const int broken = (x > 12 && x < 18) || (y == 20 && (x & 3) == 1);
            if (!broken) a.px[y * 32 + x] = (u8)(y == 20 || y == 25 || x == 0 || x == 31 ? pc('k') : pc('E'));
        }
    for (int x = 4; x < 28; x++)
        if ((x * 5) % 7 < 4) a.px[19 * 32 + x] = (u8)pc('X'), a.px[20 * 32 + x] = (u8)pc('x');
    return a;
}

/* a small Z0PA board, thrown, turned by deg */
static img_t board_frame(int deg) {
    img_t a = img_new(14, 14);
    const float c = cosf(deg * 3.14159f / 180), s = sinf(deg * 3.14159f / 180);
    for (int y = 0; y < 14; y++)
        for (int x = 0; x < 14; x++) {
            const float fx = x - 6.5f, fy = y - 6.5f;
            const float u = fx * c + fy * s, v = -fx * s + fy * c;
            if (u < -6 || u > 6 || v < -3.5f || v > 3.5f) continue;
            int col = pc('e');
            if (u < -5 || u > 5 || v < -2.5f || v > 2.5f) col = pc('k');
            else if (u > 1 && u < 4 && v > -1.5f && v < 1.5f) col = pc('d');
            else if (v < -1.5f) col = pc('l');
            else if (((int)(u + 6) * 3 + (int)(v + 4)) % 5 == 0) col = pc('u');
            a.px[y * 14 + x] = (u8)col;
        }
    return a;
}

/* the checkpoint: a pole with Dev's flag, down or up */
static img_t flag(int up) {
    img_t a = img_new(18, 40);
    for (int y = 2; y < 37; y++) a.px[y * 18 + 2] = (u8)pc('W'), a.px[y * 18 + 3] = (u8)pc('g');
    a.px[1 * 18 + 2] = a.px[1 * 18 + 3] = (u8)pc('y');
    for (int y = 37; y < 40; y++)
        for (int x = 0; x < 7; x++) a.px[y * 18 + x] = (u8)(y == 37 ? pc('g') : pc('G'));
    const int y0 = up ? 3 : 26;
    for (int y = 0; y < 10; y++)
        for (int x = 0; x < 13 - (y > 4 ? y - 4 : 4 - y) / 2; x++) {
            int c = up ? pc('r') : pc('G');
            if (up && x > 3 && x < 7 && y > 1 && y < 8) c = pc('w');            /* an F */
            if (up && x >= 7 && x < 10 && (y == 2 || y == 4)) c = pc('w');
            if (y == 0 || y == 9) c = up ? pc('R') : pc('D');
            a.px[(y0 + y) * 18 + 4 + x] = (u8)c;
        }
    return a;
}

/* a picture made bigger by num/den (nearest pixel), its colours swapped by a map "fromto..." */
static img_t img_scaled(const img_t *a, int num, int den, const char *swap) {
    img_t b = img_new(a->w * num / den, a->h * num / den);
    u8 map[256];
    for (int i = 0; i < 256; i++) map[i] = (u8)i;
    for (; swap && swap[0] && swap[1]; swap += 2) map[pc(swap[0])] = (u8)pc(swap[1]);
    for (int y = 0; y < b.h; y++)
        for (int x = 0; x < b.w; x++) b.px[y * b.w + x] = map[a->px[(y * den / num) * a->w + x * den / num]];
    return b;
}

/* a picture turned by deg degrees (clockwise) about its middle, onto a size x size square */
static img_t img_rotate(const img_t *a, int deg, int size) {
    img_t b = img_new(size, size);
    const float r = deg * 3.14159265f / 180, c = cosf(r), s = sinf(r);
    const float acx = a->w / 2.0f, acy = a->h / 2.0f, bc = size / 2.0f;
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            const float dx = x + 0.5f - bc, dy = y + 0.5f - bc;
            const int sx = (int)floorf(dx * c + dy * s + acx), sy = (int)floorf(-dx * s + dy * c + acy);
            if (sx >= 0 && sy >= 0 && sx < a->w && sy < a->h) b.px[y * size + x] = a->px[sy * a->w + sx];
        }
    return b;
}
/* the same picture with its colours mapped ("fromto..."), the outline kept */
static img_t img_recolour(const img_t *a, const char *map) {
    img_t b = img_new(a->w, a->h);
    u8 m[256];
    for (int i = 0; i < 256; i++) m[i] = (u8)i;
    for (; map[0] && map[1]; map += 2) m[pc(map[0])] = (u8)pc(map[1]);
    for (int i = 0; i < a->w * a->h; i++) b.px[i] = m[a->px[i]];
    return b;
}
u8 rot_bottom[7];

/* the drone: a Z0PA board on four propellers, a red eye; f: the propellers' blur */
static img_t drone_frame(int f) {
    img_t a = img_new(24, 14);
#define DP(x, y, c) (a.px[(y) * 24 + (x)] = (u8)(c))
    for (int x = 0; x < 24; x++) {   /* the propellers */
        const int on = f ? (x < 3 || (x > 7 && x < 16) || x > 20) : (x > 1 && x < 10) || (x > 13 && x < 22);
        if (on && (x < 11 || x > 12)) DP(x, 1, f ? pc('g') : pc('W'));
    }
    for (int k = 0; k < 2; k++) {    /* motors, arms */
        const int mx = k ? 18 : 5;
        DP(mx, 2, pc('D')), DP(mx + 1, 2, pc('D')), DP(mx, 3, pc('k')), DP(mx + 1, 3, pc('k'));
        DP(mx, 0, pc('g')), DP(mx + 1, 0, pc('g'));
        for (int i = 0; i < 4; i++) DP(k ? 17 - i : 6 + i, 4 + i / 2, pc('G'));
    }
    for (int y = 5; y < 11; y++)     /* the board */
        for (int x = 6; x < 18; x++) DP(x, y, (y == 5 || y == 10 || x == 6 || x == 17) ? pc('k') : y == 6 ? pc('l') : pc('e'));
    DP(8, 8, pc('u')), DP(15, 8, pc('u')), DP(9, 7, pc('u'));
    DP(11, 7, CY_LED), DP(12, 7, CY_LED), DP(11, 8, pc('R')), DP(12, 8, CY_LED);   /* the eye */
    DP(8, 11, pc('g')), DP(8, 12, pc('g')), DP(15, 11, pc('g')), DP(15, 12, pc('g'));
    DP(7, 12, pc('g')), DP(16, 12, pc('g'));
#undef DP
    return a;
}

/* the fake chip: a DIP package on spider's legs */
static const char *const chip_art[2][12] = {
    {
        "................",
        "................",
        "..kkkkkkkkkkkk..",
        ".kGGGGGGGGGGGGk.",
        ".kdWddddddrwdrk.",
        ".kddddddddrrdrk.",
        ".kddddddddddddk.",
        "..kkkkkkkkkkkk..",
        "..W.W..W.W..W.W.",
        ".W..W.W..W.W..W.",
        ".W...W...W...W..",
        "................",
    },
    {
        "................",
        "................",
        "..kkkkkkkkkkkk..",
        ".kGGGGGGGGGGGGk.",
        ".kdWddddddrwdrk.",
        ".kddddddddrrdrk.",
        ".kddddddddddddk.",
        "..kkkkkkkkkkkk..",
        "..W.W..W.W..W.W.",
        "..W..W..W..W..W.",
        "...W..W..W..W..W",
        "................",
    },
};

void sprites_init(void) {
    set(SP_DEV_STAND, img_art(dev_stand, 32));
    for (int i = 0; i < 4; i++) set(SP_DEV_WALK1 + i, compose(dev_stand, 32, dev_legs[i], 24, 8, 0));
    set(SP_DEV_JUMP, compose(dev_stand, 32, dev_jump_legs, 24, 8, 0));
    set(SP_DEV_FALL, compose(dev_stand, 32, dev_fall_legs, 24, 8, 0));
    set(SP_DEV_SHOOT, img_art(dev_stand, 32));
    set(SP_DEV_UP, compose(dev_stand, 32, dev_up_torso, 16, 8, 0));
    {   /* ducking: the top 24 rows down by 8, the crouched legs under them */
        const char *rows[32];
        for (int y = 0; y < 8; y++) rows[y] = "";
        for (int y = 0; y < 20; y++) rows[8 + y] = dev_stand[y];
        for (int y = 0; y < 4; y++) rows[28 + y] = dev_duck_legs[y];
        set(SP_DEV_DUCK, img_art(rows, 32));
    }
    set(SP_DEV_RELOAD, compose(dev_stand, 32, dev_pump_torso, 16, 8, 0));
    set(SP_DEV_HURT, compose(dev_stand, 32, dev_fall_legs, 24, 8, 0));
    dev_puppet();   /* the body redrawn as a puppet, the head kept */

    set(SP_ZOM_WALK1, img_art(zom_walk, 32));
    for (int i = 0; i < 3; i++) set(SP_ZOM_WALK2 + i, compose(zom_walk, 32, zom_legs[i], 23, 8, 0));
    set(SP_ZOM_ATK1, compose(zom_walk, 32, zom_atk_arms[0], 13, 6, 0));
    set(SP_ZOM_ATK2, compose(zom_walk, 32, zom_atk_arms[1], 13, 6, 0));
    set(SP_ZOM_DEAD, img_art(zom_dead, 32));

    set(SP_FAN_WALK1, compose(fan_walk, 32, fan_legs[0], 24, 8, 0));
    set(SP_FAN_WALK2, compose(fan_walk, 32, fan_legs[1], 24, 8, 0));
    set(SP_FAN_WALK3, compose(fan_walk, 32, fan_legs[2], 24, 8, 0));
    set(SP_FAN_WALK4, compose(fan_walk, 32, fan_legs[1], 24, 8, 0));
    set(SP_FAN_THROW1, compose(fan_walk, 32, fan_throw1, 0, 20, 0));
    set(SP_FAN_THROW2, compose(fan_walk, 32, fan_throw2, 0, 20, 0));
    set(SP_FAN_DEAD, img_art(fan_dead, 32));
    fan_puppets();   /* the bodies redrawn as puppets, the heads kept */

    set(SP_ZOPA, zopa_frame(0));
    set(SP_ZOPA2, zopa_frame(1));
    set(SP_ZOPA3, zopa_frame(2));
    set(SP_ZOPA_DEAD, zopa_dead());
    for (int i = 0; i < 4; i++) set(SP_BOARD1 + i, board_frame(i * 45));

    set(SP_RES, img_art(it_res, 16));
    set(SP_CAP, img_art(it_cap, 16));
    set(SP_CER, img_art(it_cer, 16));
    set(SP_LED, img_art(it_led, 16));
    set(SP_XTAL, img_art(it_xtal, 16));
    set(SP_DIP, img_art(it_dip, 16));
    set(SP_RP2350, img_art(it_rp, 16));
    set(SP_PSRAM, img_art(it_psram, 16));
    set(SP_HDMI, img_art(it_hdmi, 16));
    set(SP_PCB, img_art(it_pcb, 16));
    set(SP_COFFEE, img_art(it_coffee, 16));
    set(SP_FLASH, img_art(fx_flash, 9));
    set(SP_FLASH_UP, img_art(fx_flash_up, 10));
    {   /* aimed down: the up one upside down */
        const img_t *u = &spr[SP_FLASH_UP][0];
        img_t d = img_new(u->w, u->h);
        for (int y = 0; y < u->h; y++) memcpy(d.px + y * u->w, u->px + (u->h - 1 - y) * u->w, (size_t)u->w);
        set(SP_FLASH_DOWN, d);
    }
    set(SP_SHELL, img_art(hud_shell, 8));
    set(SP_HEART, img_art(hud_heart, 8));
    set(SP_HEART0, img_art(hud_heart0, 8));
    {   /* Dev's face for the panel: the stand frame's head */
        img_t a = img_new(18, 16);
        const img_t *s = &spr[SP_DEV_STAND][0];
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 18; x++) a.px[y * 18 + x] = s->px[y * s->w + x + 6];
        set(SP_FACE, a);
    }
    set(SP_DRONE1, drone_frame(0));
    set(SP_DRONE2, drone_frame(1));
    set(SP_CHIP1, img_art(chip_art[0], 12));
    set(SP_CHIP2, img_art(chip_art[1], 12));
    {   /* the superfan: a fan and a half, in a red Z0PA hoodie */
        static const char *const swap = "erERlo";
        const int src[6] = {SP_ZOM_WALK1, SP_ZOM_WALK2, SP_ZOM_WALK3, SP_ZOM_WALK4, SP_ZOM_ATK1, SP_ZOM_ATK2};
        for (int i = 0; i < 6; i++) set(SP_SUPER1 + i, img_scaled(&spr[src[i]][0], 3, 2, swap));
    }
    {   /* the Z0PA King: the board twice the size, a crown on its resident */
        static const char *const crown[9] = {
            "..y.....y.....y..",
            ".yYy...yYy...yYy.",
            ".yYy...yYy...yYy.",
            ".yYYy.yYrYy.yYYy.",
            ".yYYYyYYYYYyYYYy.",
            ".yYrYYYbYbYYYrYy.",
            ".YYYYYYYYYYYYYYY.",
            ".kkkkkkkkkkkkkkk.",
            ".................",
        };
        img_t c = img_art(crown, 9);
        for (int f = 0; f < 3; f++) {
            img_t z = zopa_frame(f), b = img_scaled(&z, 2, 1, NULL), k = img_new(64, 60);
            for (int y = 0; y < 52; y++) memcpy(k.px + (y + 8) * 64, b.px + y * 64, 64);
            const int top = f == 1 ? 10 : f == 2 ? 4 : 6;   /* the crown rides the resident's squash */
            for (int y = 0; y < 9; y++)
                for (int x = 0; x < c.w; x++)
                    if (c.px[y * c.w + x] && y + top + 2 >= 0) k.px[(y + top + 2) * 64 + 26 + x] = c.px[y * c.w + x];
            free(z.px), free(b.px);
            set(SP_KING1 + f, k);
        }
        free(c.px);
    }
    {   /* a shell in Dev's hand */
        static const char *const sh[5] = {"kkk", "kwk", "krk", "kuk", "kkk"};
        set(SP_SHELL_SMALL, img_art(sh, 5));
    }
    {   /* Dev's deaths: charred, covered, toppling (the standing frame turned back) */
        static const char *const charred = "rkRkwGWGgGGdsDSdcDCdjDJdnkNkhkbDBdyGYGuGtG";
        static const char *const pooped = "rxRXwqWqgxGXsqSxcqCxjxJXnXNXhXbxBXyqYxuqtq";
        set(SP_DEV_CHAR, img_recolour(&spr[SP_DEV_STAND][0], charred));
        set(SP_DEV_POOP, img_recolour(&spr[SP_DEV_STAND][0], pooped));
        img_t fall;   /* falling: legs together, the gun gone */
        dev_fall_pose(&fall);
        img_t pfall = img_recolour(&fall, pooped);
        for (int k = 0; k < 7; k++) {
            set(SP_DEV_ROT0 + k, img_rotate(&fall, -15 * k, 44));
            set(SP_DEV_PROT0 + k, img_rotate(&pfall, -15 * k, 44));
            const img_t *r = &spr[SP_DEV_ROT0 + k][0];
            for (int y = 0; y < 44; y++)
                for (int x = 0; x < 44; x++)
                    if (r->px[y * 44 + x]) rot_bottom[k] = (u8)y;
        }
        set(SP_DEV_DEAD, img_rotate(&fall, -90, 44));
        free(fall.px), free(pfall.px);
        img_t cap = img_new(18, 8);   /* his cap, the top rows of the head */
        const img_t *st = &spr[SP_DEV_STAND][0];
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 18; x++) cap.px[y * 18 + x] = st->px[y * st->w + x + 7];
        set(SP_DEV_CAP, cap);
    }
    /* Dev half there, for while nothing can hurt him: a checkerboard of his
     * pixels, the other half each frame, so the two blend on the screen */
    for (int sp = SP_DEV_STAND; sp < SP_DEV_DEAD; sp++)
        for (int f = 0; f < 2; f++)
            for (int ph = 0; ph < 2; ph++) {
                const img_t *a = &spr[sp][f];
                img_t g = img_new(a->w, a->h);
                for (int y = 0; y < a->h; y++)
                    for (int x = 0; x < a->w; x++)
                        if (((x + y + ph) & 1) == 0) g.px[y * a->w + x] = a->px[y * a->w + x];
                dev_ghost[sp][f][ph] = g;
            }
    set(SP_FLAG0, flag(0));
    set(SP_FLAG1, flag(1));
}
