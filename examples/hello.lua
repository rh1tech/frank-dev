-- hello.lua: Lua on the board. run hello.lua one two
print("Hello from Lua on the board! " .. _VERSION)
for i = 0, #arg do print(string.format("  arg[%d] = %s", i, arg[i])) end
print("Привет, Ελλάδα, ½ + ¼ = ¾")
print(string.format("sqrt(2) = %.10f, sin(1) = %f", math.sqrt(2), math.sin(1)))
print("64-bit: " .. 1234567890123 // 7 .. " rem " .. 1234567890123 % 7)
local t = {}
for i = 1, 10 do t[i] = i * i end
print("squares: " .. table.concat(t, " "))
local f = io.open("hello.txt", "w")
f:write("written by hello.lua\n")
f:close()
for line in io.lines("hello.txt") do print("read back: " .. line) end
os.remove("hello.txt")
local now = fk.rtc.get()
if now then print(string.format("the clock: %04d-%02d-%02d %02d:%02d", now.year, now.month, now.day, now.hour, now.min)) end
fk.text.puts(0, fk.text.rows() - 1, " fk.text.puts on the bottom row ", fk.attr(fk.BLACK, fk.CYAN))
return 42
