-- oSBM living villages, world side (a world server script context, added
-- by /worldserver.config.patch.lua).
--
-- NPCs killed on this world (recorded by /scripts/osbm/npcs/living.lua)
-- come back the next time a player arrives, where they first stood.
--
-- On planet surfaces, small groups of travellers of every species (mostly
-- villagers, some guards and merchants, now and then bandits) turn up just
-- off screen whenever few NPCs are around a player, up to a limit per
-- world; they stay, so the world fills up as it is explored.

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

local population = {
  interval = 15,
  radius = 70,
  wanted = 6,
  worldLimit = 40,
  species = {"human", "apex", "avian", "floran", "glitch", "hylotl", "novakid"},
  -- {npc type, weight}
  types = {{"villager", 10}, {"villageguard", 4}, {"merchant", 2}, {"bandit", 2}},
}

local function pick(list)
  local total = 0
  for _, entry in ipairs(list) do total = total + entry[2] end
  local roll = math.random() * total
  for _, entry in ipairs(list) do
    roll = roll - entry[2]
    if roll <= 0 then return entry[1] end
  end
  return list[1][1]
end

local function groundNear(x, y)
  local hit = world.lineTileCollisionPoint({x, y + 25}, {x, y - 35})
  if not hit then return nil end
  local spot = {hit[1][1], hit[1][2] + 2.6}
  if world.pointTileCollision(spot) or world.pointTileCollision({spot[1], spot[2] + 2}) then return nil end
  if world.liquidAt({spot[1] - 1, spot[2] - 2, spot[1] + 1, spot[2] + 1}) then return nil end
  return spot
end

local function populateAround(playerId)
  local position = world.entityPosition(playerId)
  if not position then return end
  local nearby = world.entityQuery(position, population.radius, {includedTypes = {"npc"}})
  if #nearby >= population.wanted then return end

  local count = world.getProperty("osbm.travellers") or 0
  if count >= population.worldLimit then return end

  local side = math.random() < 0.5 and -1 or 1
  local x = position[1] + side * (35 + math.random() * 15)
  local spot = groundNear(x, position[2])
  if not spot then return end

  local species = population.species[math.random(#population.species)]
  local npcType = pick(population.types)
  local size = npcType == "bandit" and math.random(2, 3) or math.random(1, 3)
  local level = world.threatLevel and world.threatLevel() or 1
  for i = 1, size do
    local at = {spot[1] + (i - 1) * 2 * side, spot[2]}
    -- Mixed groups: each traveller may be of another species.
    if npcType ~= "bandit" and math.random() < 0.5 then
      species = population.species[math.random(#population.species)]
    end
    local ok, id = pcall(world.spawnNpc, at, species, npcType, level, nil, {scriptConfig = {osbmExtra = true}})
    if ok and id then count = count + 1 end
  end
  world.setProperty("osbm.travellers", count)
end

local function populate()
  if not world.terrestrial() or world.getProperty("nonCombat") or world.getProperty("ship.fuel") ~= nil then
    return
  end
  for _, playerId in ipairs(world.players()) do
    populateAround(playerId)
  end
end

function update(dt)
  self.populateIn = (self.populateIn or population.interval) - (dt or 0)
  if self.populateIn <= 0 then
    self.populateIn = population.interval
    local ok, err = pcall(populate)
    if not ok then sb.logWarn("[osbm] population: %s", err) end
  end

  if not self.respawnIn then return end
  self.respawnIn = self.respawnIn - (dt or 0)
  if self.respawnIn > 0 then return end
  self.respawnIn = nil
  respawnDead()
end
