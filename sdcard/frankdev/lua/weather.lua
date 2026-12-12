-- weather.lua: the weather now, from wttr.in over HTTPS. run weather.lua [city]
local city = (arg[1] or "Athens"):gsub(" ", "+")
local st = fk.net.status()
if not st.online then
  print("not online: join a network first (F9, Network, or: net join SSID PASSWORD)")
  return 1
end
print("asking wttr.in about " .. city:gsub("+", " ") .. "...")
-- 0: today only, Q: no heading, T: no colours, M: m/s for the wind
local body, status = fk.net.get("https://wttr.in/" .. city .. "?0QTM&lang=en", 32768)
if not body then
  print("no answer: " .. tostring(status))
  return 1
end
if status ~= 200 then
  print("wttr.in says HTTP " .. status)
  return 1
end
fk.text.attr(fk.attr(fk.YELLOW, fk.BLACK))
print(body)
fk.text.attr(fk.attr(fk.GREY, fk.BLACK))
local line = fk.net.get("https://wttr.in/" .. city .. "?format=%l:+%C,+%t,+feels+%f,+%h+humidity,+wind+%w", 1024)
if line then print(line) end
