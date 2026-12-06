-- gfx.lua: lines, circles and text at 640x480 in 16 colours, a ball on two
-- buffers; a key (or three seconds with "auto") ends it.
local auto = arg[1] == "auto"
assert(fk.gfx.open(640, 480, 4), "no graphics mode")
local two = fk.gfx.double()
local g = fk.gfx.info()
local x, y, vx, vy, r = 320, 300, 5, 4, 24
local frames, t0 = 0, fk.time_us()
while true do
  fk.gfx.clear(1)
  for k = 0, 15 do fk.gfx.fill(k * 40, 0, 40, 60, k) end
  for k = 0, 16 do fk.gfx.line(0, g.h - 1, k * (g.w - 1) // 16, 120, k % 15 + 1) end
  fk.gfx.circle(480, 240, 80, 15)
  fk.gfx.disc(x, y, r, 14)
  fk.gfx.text(16, 80, string.format(" Lua: %dx%d, %d bits%s ", g.w, g.h, g.bpp, two and ", two buffers" or ""), 15, 4)
  if two then fk.gfx.flip() else fk.gfx.vsync() end
  frames = frames + 1
  x, y = x + vx, y + vy
  if x < r or x > g.w - r then vx = -vx end
  if y < 120 + r or y > g.h - r then vy = -vy end
  if auto and fk.time_us() - t0 > 3000000 then break end
  if not auto and fk.key() then break end
end
local t = (fk.time_us() - t0) / 1e6
fk.gfx.close()
print(string.format("%d frames in %.2f s: %.1f a second", frames, t, frames / t))
