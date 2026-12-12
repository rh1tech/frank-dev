-- media.lua: PicoMite V8's additions from Lua: a picture, music in the
-- background, an effect, JSON.  run media.lua PICTURE SONG [EFFECT.wav]
local pic, song, fx = ...
if not pic or not song then print("run media.lua PICTURE SONG [EFFECT.wav]") return end
print(fk.json.encode({picture = pic, song = song}))
if not fk.music.play(song) then print(song .. ": cannot be played") return end
if fk.gfx.open(320, 240, 16) then
  fk.image.draw(pic)
  local s = fx and fk.sound.load(fx)
  for i = 1, 5 do
    if s then fk.sound.play(s, 80, i * 40 - 120, 800 + i * 100) end
    fk.sleep(600)
  end
  fk.key_wait()
  fk.gfx.close()
end
local state, pos, len = fk.music.info()
print(state, pos .. " ms of " .. len)
fk.music.stop()
