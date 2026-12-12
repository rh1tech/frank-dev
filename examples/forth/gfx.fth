\ Graphics through the board's API by name (FK: makes a constant of a firmware function)
fk: fk_gfx_open  gopen
fk: fk_gfx_close gclose
fk: fk_gfx_line  gline
fk: fk_gfx_disc  gdisc
fk: fk_gfx_text  gtext
fk: fk_key_wait  keywait
create k 8 allot
: line ( x0 y0 x1 y1 c -- )  gline call5 drop ;
: rays ( -- )  64 0 do  160 120  i 5 * 0    i 15 mod 1+  line
                     160 120  i 5 * 239  i 7 mod 8 +  line  loop ;
320 240 8 gopen call3 drop
rays
160 120 40 14 gdisc call4 drop
8 8 s" pForth on frank-dev" fk-z 15 -1 gtext call5 drop
k keywait call1 drop
gclose call0 drop
