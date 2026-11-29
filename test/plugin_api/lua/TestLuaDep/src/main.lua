-- TestLuaDep — plugin_api Lua test plugin (F2 dependency ordering).
--
-- Hard-depends on TestBase through plugin.yml `depend`. Alphabetically
-- it sorts before TestBase too, so its "enabled after dependency" line
-- landing after TestBase's in the log proves the Lua manifest feeds the
-- same dependency graph the native descriptors do.
local function onEnable()
    log.info("enabled after dependency")
    return true
end

local function onDisable()
    log.info("disabled")
end

return {
    onEnable = onEnable,
    onDisable = onDisable,
}
