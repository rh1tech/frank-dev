// Graphics through import "fk": a starfield, 320x240 in 256 colours
import "fk" for Fk, Gfx
import "random" for Random
var rnd = Random.new()
Gfx.open(320, 240, 8)
for (i in 0...64) Gfx.palette(i, (i * 4) * 65793)
var stars = (0...150).map {|i| [rnd.float(-1, 1), rnd.float(-1, 1), rnd.float(0.1, 1)] }.toList
while (Fk.key() == null) {
  Gfx.clear(0)
  for (s in stars) {
    s[2] = s[2] - 0.01
    if (s[2] <= 0.01) s[2] = 1
    var x = 160 + s[0] / s[2] * 80
    var y = 120 + s[1] / s[2] * 80
    Gfx.fill(x.floor, y.floor, 2, 2, (63 - s[2] * 60).floor)
  }
  Gfx.text(4, 4, "Wren: a key ends", 63, -1)
  Gfx.vsync()
}
Gfx.close()
