REM SYS calls any function of the firmware by name (docs/api.md)
SYS "fk_gfx_open", 320, 240, 8 TO fb%
IF fb% = 0 THEN PRINT "no graphics" : END
FOR I% = 0 TO 99
  SYS "fk_gfx_line", RND(320), RND(240), RND(320), RND(240), RND(255)
NEXT
SYS "fk_gfx_text", 8, 8, "SYS fk_gfx_line, from BBC BASIC", 15, 0
SYS "fk_beep", 660, 120
A$ = GET$
SYS "fk_gfx_close"
SYS "fk_time_us" TO T%
PRINT "fk_time_us: "; T%
