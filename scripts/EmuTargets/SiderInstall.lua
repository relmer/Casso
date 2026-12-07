-- Headless driver for MakeSiderReferenceImages.ps1. Every 30 frames it writes
-- the 40-column text screen to screen.txt. It types the contents of keys.txt
-- when that file appears, loads the disk image in swap.txt ("<instance name>
-- <path>"), and exits MAME when quit.txt appears. All files are in the folder
-- given by the CASSO_SIDER_DIR environment variable.
local dir   = os.getenv ("CASSO_SIDER_DIR") .. "/"
local cpu   = manager.machine.devices[":maincpu"]
local space = cpu.spaces["program"]
local frame = 0

-- With CASSO_SIDER_LOG set to a file path, every controller command sent
-- through slot 7's $C0F0 is written to that file, one line per command: the
-- ID bit on the data lines at selection, the six command bytes, the data
-- bytes of a command with a short data phase ($03, $0C, $0D, $0E), and the
-- bytes read while status bit 6 (C/D) is set, the completion status and the
-- message.
local logPath   = os.getenv ("CASSO_SIDER_LOG")
local logFile   = nil
local command   = nil
local extra     = {}
local inBytes   = {}
local endBytes  = {}
local status    = 0
local lastOut   = 0
local id        = 0
local taps      = {}
local shortOut  = { [0x0C] = 8, [0x0E] = 3 }
local shortIn   = { [0x03] = 4, [0x0D] = 1 }
local kMaxIn    = 8

local function hex (bytes)
    local parts = {}

    for _, b in ipairs (bytes) do parts[#parts + 1] = string.format ("%02X", b) end

    return table.concat (parts, " ")
end

local function flushCommand ()
    if logFile == nil or command == nil or #command < 6 then return end

    local data = extra

    if shortIn[command[1]] then
        data = {}

        for i = 1, math.min (shortIn[command[1]], #inBytes) do data[#data + 1] = inBytes[i] end
    end

    logFile:write (string.format ("%02X: %s | %s | %s\n", id, hex (command), hex (data), hex (endBytes)))
    logFile:flush ()
end

if logPath then
    logFile = io.open (logPath, "w")

    taps[#taps + 1] = space:install_write_tap (0xC0F0, 0xC0F1, "siderlog", function (offset, data, mask)
        local b = data & 0xFF

        if offset == 0xC0F1 then
            if (b & 0x80) ~= 0 then
                flushCommand ()
                id       = lastOut
                command  = {}
                extra    = {}
                inBytes  = {}
                endBytes = {}
            end
        else
            lastOut = b
        end

        if offset == 0xC0F0 and command ~= nil then
            if #command < 6 then
                command[#command + 1] = b
            elseif shortOut[command[1]] and #extra < shortOut[command[1]] then
                extra[#extra + 1] = b
            end
        end

        return data
    end)

    taps[#taps + 1] = space:install_read_tap (0xC0F0, 0xC0F1, "siderlogin", function (offset, data, mask)
        if offset == 0xC0F0 then
            status = data & 0xFF
        elseif command ~= nil and #command == 6 then
            if (status & 0x40) ~= 0 then
                if #endBytes < 2 then endBytes[#endBytes + 1] = data & 0xFF end
            elseif #inBytes < kMaxIn then
                inBytes[#inBytes + 1] = data & 0xFF
            end
        end

        return data
    end)
end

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

    -- A change to the //e's memory map removes the taps, so they are put
    -- back every frame.
    for _, tap in ipairs (taps) do
        tap:remove ()
        tap:reinstall ()
    end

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

        if logFile then
            flushCommand ()
            logFile:close ()
            logFile = nil
        end

        manager.machine:exit ()
    end
end)
