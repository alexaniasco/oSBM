-- oSBM: where the world is marked "nonCombat" (the Outpost / Ark) the
-- player still takes no damage from anything except NPCs it has angered
-- (see /scripts/osbm/npcs/living.lua). Loaded after /stats/player_primary.lua
-- in the same status context.

local osbmBaseApplyDamageRequest = applyDamageRequest
function applyDamageRequest(damageRequest)
  local getProperty = world.getProperty
  local source = damageRequest.sourceEntityId
  if not getProperty("nonCombat") or not source or not world.entityExists(source)
      or world.entityType(source) ~= "npc" then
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
