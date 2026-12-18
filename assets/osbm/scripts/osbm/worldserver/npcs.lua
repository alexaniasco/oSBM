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
  self.clearWanted = true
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

-- Wanted level -------------------------------------------------------------
--
-- Hurting or killing townsfolk and police (reported by
-- /scripts/osbm/npcs/living.lua) and wrecking the place with explosives
-- (reported by the engine through osbmDestruction) build up heat. Heat
-- gives up to five stars, and while a player has stars the police come
-- for them: officers with sidearms first, then heavily armed special
-- units, more and tougher with every star. With no new crime for a while
-- the stars blink and drop one by one; dying, leaving the world or
-- losing every star sends the police away. This holds in the Outpost / Ark
-- as well, so its people are worth treating well. The stars are published as a
-- world property, osbm.wanted.<player uuid> = {stars, searching}, which
-- the client draws at the top of the screen.

local wanted = {
  thresholds = {8, 35, 90, 180, 320},
  tilesPerHeat = 6,
  heatPerObject = 1.5,
  coolDownAfter = 20,
  starLossInterval = 12,
  checkInterval = 1,
  -- Police on the street per star, and how often reinforcements arrive.
  officers = {2, 4, 6, 8, 11},
  reinforceEvery = 6,
  spawnMin = 28, spawnMax = 42,
  swatFromStars = 3,
}

local players = {}   -- entity id -> {heat, stars, lastCrime, lastStarLoss, police = {ids}, reinforceIn}

-- A player arriving starts with a clean record on this world.
local function clearArrivals()
  if not self.clearWanted then return end
  self.clearWanted = false
  for _, playerId in ipairs(world.players()) do
    if not players[playerId] then
      local uuid = world.entityUniqueId(playerId)
      if uuid then world.setProperty("osbm.wanted." .. uuid, nil) end
    end
  end
end

local function starsFor(heat)
  local stars = 0
  for i, threshold in ipairs(wanted.thresholds) do
    if heat >= threshold then stars = i end
  end
  return stars
end

local function publish(playerId, state)
  local uuid = state.uuid or world.entityUniqueId(playerId)
  if not uuid then return end
  state.uuid = uuid
  local searching = state.stars > 0 and world.time() - state.lastCrime > wanted.coolDownAfter
  local value = state.stars > 0 and {stars = state.stars, searching = searching} or nil
  if state.published == nil or state.published.stars ~= (value and value.stars)
      or state.published.searching ~= (value and value.searching) then
    world.setProperty("osbm.wanted." .. uuid, value)
    state.published = {stars = value and value.stars, searching = value and value.searching}
  end
end

local function standDown(state)
  for _, id in ipairs(state.police or {}) do
    if world.entityExists(id) then
      world.sendEntityMessage(id, "osbmStandDown")
    end
  end
  state.police = {}
end

local function stateFor(playerId)
  local state = players[playerId]
  if not state then
    state = {heat = 0, stars = 0, lastCrime = 0, lastStarLoss = 0, police = {}, reinforceIn = 0}
    players[playerId] = state
  end
  return state
end

local function addHeat(playerId, amount)
  if not playerId or not amount or amount <= 0 then return end
  if world.entityType(playerId) ~= "player" then return end
  -- The Outpost / Ark counts too: mistreat its people and the police come.
  -- Ships stay out of it.
  if world.getProperty("ship.fuel") ~= nil then return end
  local state = stateFor(playerId)
  state.heat = math.min(state.heat + amount, wanted.thresholds[#wanted.thresholds] * 1.5)
  state.lastCrime = world.time()
  local stars = starsFor(state.heat)
  if stars > state.stars then
    state.stars = stars
    state.reinforceIn = 0
  end
  publish(playerId, state)
end

-- Called by NPC scripts (world.callScriptContext).
function osbmCrime(playerId, amount)
  addHeat(playerId, amount)
end

-- Called by the engine when explosions or fire wreck tiles and objects.
function osbmDestruction(sourceId, tiles, objects)
  addHeat(sourceId, (tiles or 0) / wanted.tilesPerHeat + (objects or 0) * wanted.heatPerObject)
end

local function spawnOfficer(playerId, state)
  local position = world.entityPosition(playerId)
  if not position then return end
  local side = math.random() < 0.5 and -1 or 1
  local spot
  for _ = 1, 4 do
    local x = position[1] + side * (wanted.spawnMin + math.random() * (wanted.spawnMax - wanted.spawnMin))
    spot = groundNear(x, position[2])
    if spot then break end
    side = -side
  end
  if not spot then return end
  local npcType = (state.stars >= wanted.swatFromStars and math.random() < 0.35 + 0.15 * (state.stars - wanted.swatFromStars))
      and "osbmswat" or "osbmpolice"
  local species = population.species[math.random(#population.species)]
  local level = (world.threatLevel and world.threatLevel() or 1) + (state.stars - 1) * 0.5
  local ok, id = pcall(world.spawnNpc, spot, species, npcType, level, nil, {scriptConfig = {osbmStars = state.stars}})
  if ok and id then table.insert(state.police, id) end
end

local function updateWanted(dt)
  clearArrivals()
  local now = world.time()
  for playerId, state in pairs(players) do
    if not world.entityExists(playerId) then
      -- Left the world: the stars and the police go too.
      standDown(state)
      if state.uuid then world.setProperty("osbm.wanted." .. state.uuid, nil) end
      players[playerId] = nil
    else
      -- Dying wipes the slate clean.
      local health = world.entityHealth(playerId)
      if health and health[1] <= 0 then
        state.heat, state.stars = 0, 0
      end

      -- Cooling down: a star at a time once no crime has been seen for a while.
      if state.stars > 0 and now - state.lastCrime > wanted.coolDownAfter
          and now - state.lastStarLoss > wanted.starLossInterval then
        state.stars = state.stars - 1
        state.heat = state.stars > 0 and wanted.thresholds[state.stars] or 0
        state.lastStarLoss = now
      end

      local alive = {}
      for _, id in ipairs(state.police) do
        if world.entityExists(id) then table.insert(alive, id) end
      end
      state.police = alive

      if state.stars == 0 then
        if #state.police > 0 then standDown(state) end
      else
        state.reinforceIn = state.reinforceIn - dt
        if state.reinforceIn <= 0 then
          state.reinforceIn = wanted.reinforceEvery
          local missing = wanted.officers[state.stars] - #state.police
          for _ = 1, math.min(missing, 3) do
            spawnOfficer(playerId, state)
          end
        end
      end
      publish(playerId, state)
    end
  end
end

local baseUpdate = update
function update(dt)
  baseUpdate(dt)
  self.wantedIn = (self.wantedIn or wanted.checkInterval) - (dt or 0)
  if self.wantedIn <= 0 then
    self.wantedIn = wanted.checkInterval
    local ok, err = pcall(updateWanted, wanted.checkInterval)
    if not ok then sb.logWarn("[osbm] wanted level: %s", err) end
  end
end

