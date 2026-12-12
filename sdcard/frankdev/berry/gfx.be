# Graphics through import fk: 320x240, 256 colours
import fk
import math
fk.gfx.open(320, 240, 8)
for i: 0 .. 63 fk.gfx.palette(i, ((i * 4) << 16) | (255 - i * 4)) end
var r = 120
while r > 0
    fk.gfx.disc(160, 120, r, (r / 2) % 64)
    r -= 4
end
for a: 0 .. 35
    var t = a * 10 * math.pi / 180
    fk.gfx.line(160, 120, 160 + int(110 * math.cos(t)), 120 + int(110 * math.sin(t)), 255)
end
fk.gfx.text(8, 8, "Berry + fk.gfx", 255, -1)
fk.key_wait()
fk.gfx.close()
