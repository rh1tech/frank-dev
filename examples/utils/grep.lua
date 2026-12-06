-- grep.lua: lines that match, in one or more files. run grep.lua PATTERN FILE...
-- PATTERN is a Lua pattern: "fk_%w+", "^#include", "%d%d:%d%d"...
local pattern = arg[1]
if not pattern or not arg[2] then
  print("grep.lua PATTERN FILE...   (a Lua pattern: fk_%w+, ^#include, %d+)")
  return 1
end
local found = 0
for i = 2, #arg do
  local f = io.open(arg[i], "r")
  if not f then
    print(arg[i] .. ": cannot open it")
  else
    local n = 0
    for line in f:lines() do
      n = n + 1
      local s, e = line:find(pattern)
      if s then
        found = found + 1
        fk.text.attr(fk.attr(fk.LIGHTCYAN, fk.BLACK))
        io.write(string.format("%s:%d: ", arg[i], n))
        fk.text.attr(fk.attr(fk.GREY, fk.BLACK))
        io.write(line:sub(1, s - 1))
        fk.text.attr(fk.attr(fk.YELLOW, fk.BLACK))
        io.write(line:sub(s, e))
        fk.text.attr(fk.attr(fk.GREY, fk.BLACK))
        print(line:sub(e + 1))
      end
    end
    f:close()
  end
end
print(found .. " lines")
