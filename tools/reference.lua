-- Runs from the isolated EmuHawk directory. Never write to game memory.
local f = assert(io.open("driver.log","w"))
local function run()
    assert(emu.framecount()==0 and emu.getsystemid()=="GEN","power-on frame missed")
    local input = assert(io.open("pad.raw","rb"))
    local pads = input:read("*a")
    input:close()
    local config = assert(io.open("pass.txt","r"))
    local full = tonumber(config:read("*l"))
    local stills = {}
    for line in config:lines() do stills[tonumber(line)] = true end
    config:close()
    local keys = {"Up","Down","Left","Right","A","B","C","Start"}
    local out = assert(io.open("pairs.raw","wb"))
    local function word(i) return memory.read_u16_be(i,"Observer") end
    local function count(i) return word(i)+65536*word(i+2) end
    memory.write_u16_be(0,full,"Observer")
    client.unpause()
    for i = 0,#pads-1 do
        local state = {Reset=false,Power=false}
        for j,key in ipairs(keys) do
            state["P1 "..key] = (pads:byte(i+1) & (1 << (j-1))) ~= 0
        end
        joypad.set(state)
        emu.frameadvance()
        assert(emu.framecount()==i+1 and count(12)==i,"frame gap")
        local n = count(4)
        assert(count(8)==0 and n>0 and n%32==0,"invalid or overflowing capture")
        assert(out:write(memory.read_bytes_as_binary_string(16,n,"Observer")))
        if full==1 and stills[i] then client.screenshot("shot-"..i..".png") end
        if i%500==0 then f:write("frame ",i,"\n"); f:flush() end
    end
    assert(out:close())
    if full==1 then
        local save = assert(io.open("endpoint.raw","wb"))
        assert(save:write(memory.read_bytes_as_binary_string(0,16384,"SRAM")))
        assert(save:close())
    end
end
local ok, err = pcall(run)
f:write(ok and "ok" or tostring(err),"\n")
f:close()
client.exitCode(ok and 0 or 1)
