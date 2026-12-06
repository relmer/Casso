-- Headless driver for MakeSiderReferenceImages.ps1. Every 30 frames it writes
-- the 40-column text screen to screen.txt. It types the contents of keys.txt
-- when that file appears, loads the disk image in swap.txt ("<instance name>
-- <path>"), and exits MAME when quit.txt appears. All files are in the folder
-- given by the CASSO_SIDER_DIR environment variable.
local dir   = os.getenv ("CASSO_SIDER_DIR") .. "/"
local cpu   = manager.machine.devices[":maincpu"]
local space = cpu.spaces["program"]
local frame = 0

local function decode (b)
    local c = (b & 0x3F) + 0x40

    if b >= 0x80 then c = b & 0x7F end
    if c >= 0x60 and b < 0x80 then c = c - 0x40 end
    if c < 0x20 then c = c + 0x40 end

    return string.char (c)
end

local function screen ()
    local rows = {}

    for row = 0, 23 do
        local base = 0x400 + (row % 8) * 0x80 + (row // 8) * 0x28
        local line = {}

        for col = 0, 39 do
            line[#line + 1] = decode (space:read_u8 (base + col))
        end

        rows[#rows + 1] = table.concat (line)
    end

    return table.concat (rows, "\n")
end

sub = emu.add_machine_frame_notifier (function ()
    frame = frame + 1

    if frame % 30 ~= 0 then return end

    local f = io.open (dir .. "screen.txt", "w")

    if f then
        f:write (screen () .. "\n-- frame " .. frame .. "\n")
        f:close ()
    end

    local k = io.open (dir .. "keys.txt", "r")

    if k then
        local text = k:read ("a")

        k:close ()
        os.remove (dir .. "keys.txt")
        text = text:gsub ("\\r", "\r"):gsub ("\\e", "\27")
        manager.machine.natkeyboard:post (text)
    end

    local w = io.open (dir .. "swap.txt", "r")

    if w then
        local line = w:read ("l")

        w:close ()
        os.remove (dir .. "swap.txt")

        local name, path = line:match ("^(%S+)%s+(.+)$")

        for _, img in pairs (manager.machine.images) do
            if img.instance_name == name then img:load (path) end
        end
    end

    local q = io.open (dir .. "quit.txt", "r")

    if q then
        q:close ()
        os.remove (dir .. "quit.txt")
        manager.machine:exit ()
    end
end)
