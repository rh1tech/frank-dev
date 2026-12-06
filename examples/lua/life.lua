-- life.lua: Conway's Game of Life, 100x75 cells at 320x240. Space: a new
-- random world, G: a glider gun, any other key ends it.
local W, H, S = 100, 75, 3
local cells, nextc = {}, {}

local function clear() for i = 0, W * H - 1 do cells[i] = 0 end end
local function random_world() for i = 0, W * H - 1 do cells[i] = math.random() < 0.25 and 1 or 0 end end
local function gun()
  clear()
  local g = {
    "........................O...........",
    "......................O.O...........",
    "............OO......OO............OO",
    "...........O...O....OO............OO",
    "OO........O.....O...OO..............",
    "OO........O...O.OO....O.O...........",
    "..........O.....O.......O...........",
    "...........O...O....................",
    "............OO......................"}
  for y, row in ipairs(g) do
    for x = 1, #row do if row:sub(x, x) == "O" then cells[(y + 5) * W + x + 5] = 1 end end
  end
end

assert(fk.gfx.open(320, 240, 8), "no graphics mode")
fk.gfx.palette(0, 0x000818)
fk.gfx.palette(1, 0x40FF80)
fk.gfx.palette(2, 0x103020)
fk.gfx.double()
random_world()
local gen, t0 = 0, fk.time_us()
while true do
  local code, ch = fk.key()
  if code then
    if ch == " " then random_world()
    elseif ch == "g" or ch == "G" then gun()
    else break end
  end
  fk.gfx.clear(0)
  local alive = 0
  for y = 0, H - 1 do
    local up, here, down = ((y - 1) % H) * W, y * W, ((y + 1) % H) * W
    for x = 0, W - 1 do
      local l, r = (x - 1) % W, (x + 1) % W
      local n = cells[up + l] + cells[up + x] + cells[up + r] + cells[here + l] + cells[here + r]
              + cells[down + l] + cells[down + x] + cells[down + r]
      local c = cells[here + x]
      local v = (n == 3 or (c == 1 and n == 2)) and 1 or 0
      nextc[here + x] = v
      if v == 1 then
        alive = alive + 1
        fk.gfx.fill(10 + x * S, 4 + y * S, S - 1, S - 1, 1)
      end
    end
  end
  cells, nextc = nextc, cells
  gen = gen + 1
  fk.gfx.text(10, 228, string.format("generation %d, %d alive  (Space, G)", gen, alive), 1, 0)
  fk.gfx.flip()
end
local t = (fk.time_us() - t0) / 1e6
fk.gfx.close()
print(string.format("life: %d generations, %.1f a second", gen, gen / t))
