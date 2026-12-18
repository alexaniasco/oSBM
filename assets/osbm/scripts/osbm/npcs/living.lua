-- oSBM living villages, NPC side. Loaded after /npcs/bmain.lua in the same
-- script context, so it wraps that script's engine callbacks.
--
-- Villagers, guards and merchants on planets share the player's "friendly"
-- damage team, so the player could never hurt them. Here they are put on
-- the "passive" team instead, keeping team number 1: the player can hurt
-- them, monsters cannot, and the stock AI still treats them all as one
-- village (it checks the team number).
--
-- Hurting one makes it hostile (the NPC type's own hostileDamageTeam) and
-- raises the alarm: nearby NPCs get the stock "attack" notification, so
-- guards and armed villagers go after the player and the others flee, as
-- they do for a thief. Once no player has been near for a while they calm
-- down again.
--
-- One that dies is remembered on the world and comes back the next time a
-- player arrives (/scripts/osbm/worldserver/npcs.lua), and villages get
-- some extra villagers and guards.
--
-- Everyone can be hurt, story characters and the Outpost/Ark included
-- (/scripts/osbm/npcs/status.lua lifts the Outpost's no-combat rule for
-- them), and everyone who dies comes back when a player next arrives;
-- story characters come back with their unique id and own settings, so
-- their quests carry on. Only the player's own crew and followers are left
-- alone (they fight beside the player, and the crew system already brings
-- them back), and tenants of colony deeds are brought back by their deed.

local osbmLiving = {
  civilianTeam = {type = "passive", team = 1},
  checkInterval = 2,
  calmDownAfter = 30,
  watchRange = 60,
  alarmRange = 50,
  extraChance = 0.8,
  extraMax = 2,
  extraLimit = 60,
  -- Body sizes (percent, weight); see /stats/effects/osbmsize.
  sizes = {{75, 1}, {85, 2}, {92, 2}, {100, 8}, {108, 3}, {115, 2}, {125, 1}}
}

local function osbmPickSize()
  local total = 0
  for _, size in ipairs(osbmLiving.sizes) do total = total + size[2] end
  local roll = math.random() * total
  for _, size in ipairs(osbmLiving.sizes) do
    roll = roll - size[2]
    if roll <= 0 then return size[1] end
  end
  return 100
end

local function osbmScalePoly(poly, scale)
  if type(poly) ~= "table" then return nil end
  local scaled = {}
  for i, point in ipairs(poly) do
    scaled[i] = {point[1] * scale, point[2] * scale}
  end
  return scaled
end

-- Story characters keep their size; everyone else gets one, once.
local function osbmApplySize()
  if config.getParameter("uniqueId") then return end
  if not storage.osbmSize then storage.osbmSize = osbmPickSize() end
  if storage.osbmSize == 100 then return end
  status.setPersistentEffects("osbmSize", {"osbmsize" .. storage.osbmSize})
  local scale = storage.osbmSize / 100
  local base = mcontroller.baseParameters()
  osbmLiving.sizeParameters = {
    standingPoly = osbmScalePoly(base.standingPoly, scale),
    crouchingPoly = osbmScalePoly(base.crouchingPoly, scale)
  }
end

-- Crimes raise the attacker's wanted level, kept by the world script
-- (/scripts/osbm/worldserver/npcs.lua): {hurt, killed}.
local osbmCrimes = {
  civilian = {2, 12},
  police = {4, 20}
}

local function osbmReportCrime(playerId, amount)
  pcall(world.callScriptContext, "osbmNpcs", "osbmCrime", playerId, amount)
end

local function osbmPosition()
  return mcontroller.position()
end

local function osbmEligible()
  if recruitable and recruitable.ownerUuid and recruitable.ownerUuid() then return false end
  return true
end

local function osbmSame(a, b)
  if type(a) ~= type(b) then return false end
  if type(a) ~= "table" then return a == b end
  for k, v in pairs(a) do
    if not osbmSame(v, b[k]) then return false end
  end
  for k in pairs(b) do
    if a[k] == nil then return false end
  end
  return true
end

-- The settings this NPC was given on top of its type (a story character's
-- unique id, dialog, interaction...), so it comes back as itself.
local function osbmOwnSettings()
  local ok, mine = pcall(config.getParameter, "")
  if not ok or type(mine) ~= "table" then
    return {uniqueId = config.getParameter("uniqueId")}
  end
  local okType, typeConfig = pcall(root.npcConfig, npc.npcType())
  local base = okType and type(typeConfig) == "table" and typeConfig.scriptConfig or {}
  local own = {}
  for k, v in pairs(mine) do
    if k ~= "osbmExtra" and k ~= "osbmRespawned" and not osbmSame(v, base[k]) then
      own[k] = v
    end
  end
  return own
end

local function osbmHostileTeam()
  local team = self.behaviorConfig and self.behaviorConfig.hostileDamageTeam
  if type(team) == "table" and team.type then
    return {type = team.type, team = team.team or 1}
  end
  return {type = "enemy", team = 1}
end

-- Friendly team 1 (a villager, or one the stock scripts just reset) becomes
-- a civilian.
local function osbmMakeCivilian()
  local team = entity.damageTeam()
  if team.type == "friendly" and team.team == 1 then
    npc.setDamageTeam(osbmLiving.civilianTeam)
    storage.osbmCivilian = true
  end
end

local function osbmPlayerNear(range)
  local players = world.entityQuery(osbmPosition(), range, {includedTypes = {"player"}})
  return #players > 0
end

local function osbmSpawnExtra()
  if config.getParameter("osbmExtra") or config.getParameter("osbmRespawned") then return end
  if config.getParameter("uniqueId") or world.getProperty("nonCombat") then return end
  local npcType = npc.npcType()
  if not (npcType:find("villager") or npcType:find("guard")) then return end
  for _ = 1, osbmLiving.extraMax do
    if math.random() > osbmLiving.extraChance then return end
    local count = world.getProperty("osbm.extraNpcs") or 0
    if count >= osbmLiving.extraLimit then return end

    local base = storage.spawnPosition or osbmPosition()
    local side = math.random() < 0.5 and -1 or 1
    local target = {base[1] + side * (2 + math.random() * 6), base[2]}
    if type(findGroundPosition) == "function" then
      target = findGroundPosition(target, -6, 6)
    end
    if target then
      local params = {scriptConfig = {osbmExtra = true}}
      if world.spawnNpc(target, npc.species(), npcType, npc.level(), nil, params) then
        world.setProperty("osbm.extraNpcs", count + 1)
      end
    end
  end
end

local osbmBaseInit = init
function init()
  osbmBaseInit()
  osbmLiving.police = config.getParameter("osbmPolice") and true or false
  message.setHandler("osbmStandDown", function()
    npc.setDeathParticleBurst(nil)
    npc.setDropPools({})
    local bounds = mcontroller.boundBox()
    local position = mcontroller.position()
    local area = {bounds[1] + position[1], bounds[2] + position[2], bounds[3] + position[1], bounds[4] + position[2]}
    if world.isVisibleToPlayer(area) then
      status.addEphemeralEffect("beamoutanddie")
    else
      self.forceDie = true
    end
  end)
  if osbmLiving.police then
    -- Tougher the higher the wanted level they were sent for.
    local stars = config.getParameter("osbmStars", 1)
    status.setPersistentEffects("osbmPolice", {
      {stat = "maxHealth", baseMultiplier = 1 + 0.35 * (stars - 1)},
      {stat = "powerMultiplier", baseMultiplier = 1 + 0.2 * (stars - 1)},
      {stat = "protection", amount = 4 * (stars - 1)}
    })
    status.setResourcePercentage("health", 1.0)
    osbmLiving.eligible = false
    return
  end
  osbmLiving.eligible = osbmEligible()
  osbmLiving.timer = 0
  osbmLiving.lastPlayerNear = world.time()
  osbmLiving.lastAlarm = -math.huge
  if not osbmLiving.eligible then return end
  osbmApplySize()
  osbmMakeCivilian()
  if storage.osbmCivilian and not storage.osbmSeen then
    storage.osbmSeen = true
    osbmSpawnExtra()
  end
end

local osbmBaseUpdate = update
function update(dt)
  osbmBaseUpdate(dt)
  if osbmLiving.sizeParameters then
    mcontroller.controlParameters(osbmLiving.sizeParameters)
  end
  if not osbmLiving.eligible then return end
  osbmLiving.timer = osbmLiving.timer - dt
  if osbmLiving.timer > 0 then return end
  osbmLiving.timer = osbmLiving.checkInterval

  local team = entity.damageTeam()
  if team.type == "friendly" then
    osbmMakeCivilian()
  elseif storage.osbmCivilian and team.type ~= osbmLiving.civilianTeam.type then
    -- Hostile: calm down once no player has been around for a while.
    if osbmPlayerNear(osbmLiving.watchRange) then
      osbmLiving.lastPlayerNear = world.time()
    elseif world.time() - osbmLiving.lastPlayerNear > osbmLiving.calmDownAfter then
      npc.setDamageTeam(osbmLiving.civilianTeam)
    end
  end
end

local osbmBaseDamage = damage
function damage(args)
  osbmBaseDamage(args)
  if args and args.sourceId and world.entityType(args.sourceId) == "player" then
    -- Bandits and other outlaws are fair game; townsfolk and police are not.
    if osbmLiving.police or (osbmLiving.eligible and storage.osbmCivilian) then
      osbmLiving.lastAttacker = args.sourceId
      osbmLiving.lastAttackTime = world.time()
      osbmReportCrime(args.sourceId, (osbmLiving.police and osbmCrimes.police or osbmCrimes.civilian)[1])
    end
  end
  if not (osbmLiving.eligible and storage.osbmCivilian and args and args.sourceId) then return end
  if world.entityType(args.sourceId) ~= "player" then return end

  osbmLiving.lastPlayerNear = world.time()
  if entity.damageTeam().type == osbmLiving.civilianTeam.type then
    npc.setDamageTeam(osbmHostileTeam())
  end
  -- Raise the alarm, itself included (its own targeting only reacts to
  -- notifications from its village), at most once a second.
  if world.time() - osbmLiving.lastAlarm >= 1 then
    osbmLiving.lastAlarm = world.time()
    world.entityQuery(osbmPosition(), osbmLiving.alarmRange, {
      includedTypes = {"npc"},
      callScript = "notify",
      callScriptArgs = {{type = "attack", sourceId = entity.id(), targetId = args.sourceId}}
    })
  end
end

local osbmBaseDie = die
function die()
  osbmBaseDie()
  if osbmLiving.lastAttacker and world.time() - (osbmLiving.lastAttackTime or 0) < 6
      and not status.resourcePositive("health") then
    osbmReportCrime(osbmLiving.lastAttacker, (osbmLiving.police and osbmCrimes.police or osbmCrimes.civilian)[2])
  end
  if not osbmLiving.eligible then return end
  if tenant and tenant.isTenant and tenant.isTenant() then return end
  if status.resourcePositive("health") then return end

  local dead = world.getProperty("osbm.deadNpcs") or {}
  if #dead >= 200 then return end
  table.insert(dead, {
    type = npc.npcType(),
    species = npc.species(),
    level = npc.level(),
    seed = npc.seed(),
    position = storage.spawnPosition or osbmPosition(),
    extra = config.getParameter("osbmExtra") and true or nil,
    uniqueId = entity.uniqueId() or config.getParameter("uniqueId"),
    settings = osbmOwnSettings()
  })
  world.setProperty("osbm.deadNpcs", dead)
end
