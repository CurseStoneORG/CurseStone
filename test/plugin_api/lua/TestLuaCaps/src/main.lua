-- TestLuaCaps — the F11 capability test (SANDBOXED: no trusted flag).
-- A capability this VM lacks must HIDE the method (absent, not stubbed).
local log = log -- the core registers the global log table
local w = csApi.defaultWorld()
local hasBlockId = (w.blockId ~= nil)
local hasDamage = (w.damageEntity ~= nil)
local hasEntityObject = (w.entityObject ~= nil)
log.info(string.format("[TestLuaCaps] sandbox blockId=%d damageEntity=%d entityObject=%d",
                       hasBlockId and 1 or 0, hasDamage and 1 or 0,
                       hasEntityObject and 1 or 0))
-- G4/G2 globals: the migrated singleton tables honor the same
-- capability model — a Trusted row is HIDDEN (absent, not stubbed).
local logOk = log and log.info ~= nil
local tipOk = player and player.tip ~= nil -- Sandbox (SpawnProtection uses it)
local kickHidden = player == nil or player.kick == nil -- Trusted
local dataOk = data and data.loadYml ~= nil
local regHidden = registries == nil or registries.registerEntity == nil -- Trusted
local evtOk = events and events.on ~= nil
local schOk = scheduler and scheduler.every ~= nil
local unloadWorldOk = server and server.unloadWorld ~= nil -- Sandbox (demo compat)
local broadcastHidden = server == nil or server.broadcast == nil -- Trusted
log.info(string.format(
    "[TestLuaCaps] globals log=%d tip=%d kick=%d data=%d registries=%d events=%d sched=%d unloadWorld=%d broadcast=%d",
    logOk and 1 or 0, tipOk and 1 or 0, kickHidden and 1 or 0, dataOk and 1 or 0,
    regHidden and 1 or 0, evtOk and 1 or 0, schOk and 1 or 0,
    unloadWorldOk and 1 or 0, broadcastHidden and 1 or 0))
log.info("[TestLuaCaps] enabled")
return {
    onEnable = function() end,
    onDisable = function() end,
}
