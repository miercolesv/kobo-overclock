-- Loads the Clara BW overclock once per boot. Settings and log are in
-- /mnt/onboard/.adds/clara_oc. Delete its "enabled" file to switch it off.
local script = "/mnt/onboard/.adds/clara_oc/start.sh"
local f = io.open(script, "r")
if f then
    f:close()
    os.execute("sh " .. script .. " >/dev/null 2>&1 &")
end
