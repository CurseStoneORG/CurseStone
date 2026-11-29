-- TestLuaRegistries — plugin_api Lua test plugin (F8).
-- TRUSTED (plugin.yml trusted: true): full standard library, no VM limits.
-- Exercises the shared registries (same store the native surface writes),
-- plugin-defined custom events (events.on/fire) and event priorities.
local fired = false

local function onEnable()
    -- Trusted: io/os are open — os.time() proves it.
    log.info("trusted io ok (os.time=" .. tostring(os.time()) .. ")")

    -- Custom event round-trip through the VM-local bus.
    events.on("LuaPing", function(e)
        fired = (e.n == 1)
    end)
    events.fire("LuaPing", { n = 1 })
    log.info("lua custom event fired=" .. (fired and "1" or "0"))

    -- Same registry as the native surface: register a custom entity, then
    -- spawn it BY NAME through the normal world API.
    local ok = registries.registerEntity(91, "lua_bot", { "lbot" }, 25)
    local w = server.defaultWorld()
    local eid = w:spawnEntity("lua_bot", 0.0, 64.0, 0.0)
    log.info("lua entity: registered=" .. (ok and "1" or "0") .. " spawnEid=" .. tostring(eid))

    -- Priority argument accepted by the core bus registration.
    events.on("PlayerJoin", function(e) end, "MONITOR")
    log.info("lua priority registration ok")
    return true
end

local function onDisable()
    log.info("disabled")
end

return {
    onEnable = onEnable,
    onDisable = onDisable,
}
