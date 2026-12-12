# Graphics through fk.gfx: 320x240, 256 colours
import fk, math, random
fk.gfx.open(320, 240, 8)
for i in range(64):
    fk.gfx.palette(i, (i * 4) << 16 | (255 - i * 4))
for r in range(120, 0, -4):
    fk.gfx.disc(160, 120, r, r // 2 % 64)
for a in range(0, 360, 10):
    x = 160 + int(110 * math.cos(math.radians(a)))
    y = 120 + int(110 * math.sin(math.radians(a)))
    fk.gfx.line(160, 120, x, y, 255)
fk.gfx.text(8, 8, "MicroPython + fk.gfx", 255, -1)
fk.key_wait()
fk.gfx.close()
