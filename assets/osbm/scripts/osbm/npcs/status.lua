-- oSBM: NPCs can be hurt even where the world is marked "nonCombat" (the
-- Outpost / Ark), which the stock status script (/stats/npc_primary.lua)
-- otherwise turns every hit away for. Loaded after that script, in the
-- same status context.

local osbmBaseApplyDamageRequest = applyDamageRequest
function applyDamageRequest(damageRequest)
  local getProperty = world.getProperty
  if not getProperty("nonCombat") then
    return osbmBaseApplyDamageRequest(damageRequest)
  end
  world.getProperty = function(name, ...)
    if name == "nonCombat" then return nil end
    return getProperty(name, ...)
  end
  local ok, result = pcall(osbmBaseApplyDamageRequest, damageRequest)
  world.getProperty = getProperty
  if not ok then error(result, 0) end
  return result
end
