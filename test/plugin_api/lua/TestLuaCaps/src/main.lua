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
log.info("[TestLuaCaps] enabled")
return {
    onEnable = function() end,
    onDisable = function() end,
}
