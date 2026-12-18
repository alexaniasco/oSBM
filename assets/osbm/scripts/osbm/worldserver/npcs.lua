-- oSBM living villages, world side (a world server script context, added
-- by /worldserver.config.patch.lua). NPCs killed on this world (recorded
-- by /scripts/osbm/npcs/living.lua) come back the next time a player
-- arrives, where they first stood.

local arrivalDelay = 5

function init()
  self.respawnIn = nil
end

function addClient(clientId, isLocal)
  self.respawnIn = arrivalDelay
end

local function respawnDead()
  local dead = world.getProperty("osbm.deadNpcs")
  if type(dead) ~= "table" or #dead == 0 then return end
  world.setProperty("osbm.deadNpcs", nil)
  for _, entry in ipairs(dead) do
    local alreadyBack = type(entry) == "table" and entry.uniqueId
        and (world.loadUniqueEntity(entry.uniqueId) or 0) ~= 0
    if not alreadyBack and type(entry) == "table" and entry.type and entry.species and type(entry.position) == "table" then
      local x, y = entry.position[1], entry.position[2]
      pcall(world.loadRegion, {x - 4, y - 4, x + 4, y + 4})
      local settings = type(entry.settings) == "table" and entry.settings or {}
      settings.osbmRespawned = true
      settings.osbmExtra = entry.extra
      if entry.uniqueId then settings.uniqueId = entry.uniqueId end
      local params = {scriptConfig = settings}
      local ok, id = pcall(world.spawnNpc, entry.position, entry.species, entry.type, entry.level or 1, entry.seed, params)
      if not ok or not id then
        ok, id = pcall(world.spawnNpc, entry.position, entry.species, entry.type, entry.level or 1, nil, params)
      end
      if not ok then
        sb.logWarn("[osbm] could not bring back a %s: %s", entry.type, id)
      end
    end
  end
end

function update(dt)
  if not self.respawnIn then return end
  self.respawnIn = self.respawnIn - (dt or 0)
  if self.respawnIn > 0 then return end
  self.respawnIn = nil
  respawnDead()
end
