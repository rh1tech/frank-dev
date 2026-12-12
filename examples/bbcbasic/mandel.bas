REM Mandelbrot set in MODE 17 (640x480, 256 colours)
MODE 17
T% = TIME
FOR Y% = 0 TO 479
  ci = (Y% - 240) / 200
  FOR X% = 0 TO 639
    cr = (X% - 420) / 200
    zr = 0 : zi = 0 : N% = 0
    REPEAT
      t = zr * zr - zi * zi + cr
      zi = 2 * zr * zi + ci
      zr = t
      N% += 1
    UNTIL N% = 32 OR zr * zr + zi * zi > 4
    GCOL N% * 7 + 16
    PLOT 69, X% * 2, (479 - Y%) * 2
  NEXT
NEXT
VDU 5 : MOVE 8, 950 : GCOL 15 : PRINT "Mandelbrot: "; (TIME - T%) / 100; " s"
A$ = GET$
