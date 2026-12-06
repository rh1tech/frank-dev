-- net.lua: the network from Lua: the link, the networks around, a page
local st = fk.net.status()
if not st.online then
  print("not online: join a network first (F9, Network, or: net join SSID PASSWORD)")
  return
end
print(string.format("online: %s, %s, %d dBm", st.ssid, st.ip, st.rssi))
local aps = fk.net.scan()
if aps then
  for _, ap in ipairs(aps) do print(string.format("  %-32s %4d dBm", ap.ssid, ap.rssi)) end
end
local body, status = fk.net.get(arg[1] or "https://example.com/")
if body then
  print("HTTP " .. status .. ", " .. #body .. " bytes; the title: " .. (body:match("<title>(.-)</title>") or "?"))
else
  print("fk.net.get: " .. status)
end
