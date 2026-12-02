-- TestLuaSurface — the F11 descriptor surface test (TRUSTED): parity
-- walk, benchmark (generated vs manual path), stale handles and the
-- callback bridge. Markers greppable by the plugin_api driver.
local log = log -- the core registers the global log table
local w = csApi.defaultWorld()

-- 1. Parity: every descriptor entry must exist as a Lua method on this
--    VM's capability set (trusted here = everything present). The walk
--    is GENERIC since F13-G1: it covers every class the descriptor
--    declares (globals and handle classes alike), keyed through
--    csApiMethodKeys (globals -> the global name, handles -> cs.<class>).
local parity, missing = 0, 0
for className, methods in pairs(csApiDescriptor) do
    local key = csApiMethodKeys and csApiMethodKeys[className]
    local seen = key and csApiMethods and csApiMethods[key]
    for _, m in ipairs(methods) do
        if m.name then
            if seen and seen[m.name] then
                parity = parity + 1
            else
                missing = missing + 1
                log.info("[TestLuaSurface] parity missing: " .. className .. "." .. m.name)
            end
        end
    end
end
log.info(string.format("[TestLuaSurface] parity ok present=%d missing=%d",
                       parity, missing))

-- 2. Benchmark: the generated path (pointer-backed handle) vs the
--    manual path (name-keyed handle) — 1000 block reads each.
local runs = 1000
local wmanual = server.getWorld("world") -- the legacy name-keyed handle
local t0 = os.clock()
for i = 1, runs do
    w:blockId(0, 64, 0)
end
local t1 = os.clock()
for i = 1, runs do
    wmanual:getBlock(0, 64, 0)
end
local t2 = os.clock()
local genMs = (t1 - t0) * 1000
local manMs = (t2 - t1) * 1000
log.info(string.format("[TestLuaSurface] benchmark: generated=%.2fms manual=%.2fms (%d calls each)",
                       genMs, manMs, runs))

-- 3. Stale handles: spawn a real entity object through the generic
--    factory path (spawnEntity on a factory-registered type), take the
--    entity object handle, despawn it, and confirm the handle refuses to
--    work WITH the stale error.
-- TestBase registered plugin_body in this boot (a type with a factory):
-- the spawn builds a REAL entity object, so the handle below is live.
local eid = w:spawnEntity("plugin_body", 8.5, 64.0, 8.5)
local ent = w:entityObject(eid)
local gotId = ent and ent:runtimeId()
w:removeEntity(eid)
local ok, err = pcall(function()
    return ent:runtimeId()
end)
local staleErr = tostring(err):find("stale") ~= nil
log.info(string.format("[TestLuaSurface] stale entity handle refused=%d liveId=%s errStale=%d err=%s",
                       ok == false and 1 or 0, tostring(gotId), staleErr and 1 or 0,
                       tostring(err)))

-- 4. Callback bridge (hand-written special ergonomics, manual world
--    handle): one repeating callback; the fired marker shows the
--    registry ref works; cleanup is exercised at shutdown.
wmanual:afterTicks(5, function()
    log.info("[TestLuaSurface] callback fired")
end)

log.info("[TestLuaSurface] enabled")
return {
    onEnable = function() end,
    onDisable = function()
        log.info("[TestLuaSurface] disabled (callback refs dropped)")
    end,
}
