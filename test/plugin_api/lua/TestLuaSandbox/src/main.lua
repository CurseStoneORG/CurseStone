-- TestLuaSandbox — plugin_api Lua test plugin (F8, sandbox enforcement).
-- NOT trusted: the instruction circuit breaker must trip on the infinite
-- loop below and the plugin must never reach onEnable's success log.
local function onEnable()
    while true do end
    log.info("SANDBOX FAIL: loop returned")
    return true
end

return {
    onEnable = onEnable,
}
