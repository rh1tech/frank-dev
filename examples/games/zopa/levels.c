/* Dangerous Dev: the two levels. A letter a tile:
 *   #  brick        %  concrete    M  steel       =  girder (stood on from above)
 *   B  crate        b  carton      X  stripes     m  machine     < >  conveyors
 *   ~ &  molten solder (its top, below)   ^  pin headers, upwards
 *   .  back wall    | -  pipes     :  chain       L  lamp        k  reels on a rack
 *   p  "no Z0PA"    a  exit arrow  v  vent        s  scaffold    w  window
 *   y  a lantern    g G  工 厂 ("factory") on banners
 * and the things in them:
 *   P  Dev          D  the exit door (its bottom left)            K  a checkpoint
 *   z  a Z0PA zombie  f  a fan who throws boards  Z  a Z0PA board
 *   d  a Z0PA drone   n  a fake chip on legs       S  the Z0PA superfan
 *   Q  the Z0PA King  J  the arena's gate (shut while he lives)
 *   r c e l x i  resistor, capacitor, ceramic, LED, crystal, chip
 *   1 2 3 4  the RP2350, the PSRAM, the HDMI socket, a FRANK PCB   h  coffee
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "game.h"

static const char *const lv1[20] = {
    "####################################################################################################################",
    "#     L      :      L             L      :      L             L      :      L             L      :      L          #",
    "#         y  :          y             y  :          y             y  :         |y             y  :          y      #",
    "#          y :              ..............                         y :      1  |               y :                 #",
    "#            :              ..............                           :   ======|                 :                 #",
    "#                           ..w..w..w..w..                         i           |                                   #",
    "#                           ..............              |         =====        |                                   #",
    "#                           ....gG........              |                      |                                   #",
    "#                           .v............              |                 x x  |------------                       #",
    "# ...                       ..............      ....... |                ====         y  y      gG                 #",
    "# ...    gG                 ....r.l.r.z...      ....... |                                                          #",
    "# .p.                         ===========       .w.v.w. |             f                                  c c2      #",
    "# ...                                           ....... |         MMMMMM               f  h             ======     #",
    "# ...                     c c c            l l l..k.... |         MMMMMM            =======                   a    #",
    "# ...                   ========          ======....... |       MMMMMMMM                                           #",
    "# ... kkk                           x B                 |       MMMMMMMM         Bkk    kk             b           #",
    "#     kkk           e e             BBB                 |     MMMMMMMMMMB        Bkk    kk           B b           #",
    "#   P     r r r  B    b        z    BBB          l  Z   | K   MMMMMMMMMMB     z  B  r e rn   Z     B B b  z    D   #",
    "#%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%   %%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%>>>>>>>>>>%%%%%%%%%%%%%%%%%%%%%%%#",
    "#%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%^^^%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%#",
};
static const char *const lv2[22] = {
    "############################################################################################################################################################",
    "#       L               L               L               L               L               L               L               L            J  L                  #",
    "#------------------------------------------------------------------------------------------------------------------------------------J---------------------#",
    "#             y               y               y               y               y               y               y               y      J.................... #",
    "#                                                                x                                                                   J.................... #",
    "#                                                               ====                                                                 J..w...w...w...w...w. #",
    "#                                                                                                           d                        J.................... #",
    "#                   ..........                           3 i i                                                                       J.................... #",
    "#                   ..........                          =======                                                                      J........gG.......... #",
    "#                   .w.v.w.v.w                                                                                                       J.................... #",
    "#                   ..........                                        f               d                   c c 4                      J...v.......v.......v #",
    "#                   ....gG....                                    ==========|                            =======                     J.................... #",
    "#    gG             .....d....                                            d |             gG                        gG       ll      J........====........ #",
    "#                                                                           |                                               ====     J                     #",
    "#                                                              MMM          |                           B                            J                     #",
    "#                         x                                    MMM          |                       f   B                            J                a    #",
    "#              ez    l   ===  l  f                             MMM         ===      r r r          mmm  BBB                          J   ====       ====   #",
    "#             mmmm  ===      ===XXX                         MMMMMM    ===   |      ======          mmm  BBB  kk kk                   J                     #",
    "#             mmmm              XXX         BB              MMMMMM          |                      mmm  BBBb kk kk                   J                     #",
    "#  P   r r    mmmm              XXX  cn z   BB  e ez    Z n MMMMMMK         |   h           zn  Z  mmm  BBBb   n  z     S f       K  J           Q     D   #",
    "#%%%%%%%%%%%%%%%%%%~~~~~~~~~~~~%%%%%<<<<<<<<%%>>>>>>>>%%%%%%%%%%%%%%%%~~~~~~~~~%%%%%^^^^%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%#",
    "#%%%%%%%%%%%%%%%%%%&&&&&&&&&&&&%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%&&&&&&&&&%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%#",
};

const level_def_t levels[] = {
    {"LEVEL 1", "THE WAREHOUSE", 116, 20, lv1, {SP_RP2350, SP_PSRAM, -1}},
    {"LEVEL 2", "THE REFLOW LINE", 156, 22, lv2, {SP_HDMI, SP_PCB, -1}},
};
const int nlevels = 2;

u8 map[MAXH][MAXW];
int map_w, map_h;

int tile_at(int tx, int ty) {
    if (tx < 0 || tx >= map_w) return '#';
    if (ty < 0) return ' ';
    if (ty >= map_h) return '%';
    return map[ty][tx];
}
/* what is at a pixel: 0 nothing, else tile_solid's kinds */
int solid_at(int px, int py) {
    const int t = tile_at(px >> 4, py >> 4);
    return tile_solid[t & 127];
}
