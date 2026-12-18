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
-- Left alone: the player's crew and followers, story characters (those
-- with a unique id in their configuration), NPCs on ships, and NPCs in
-- protected places (the outpost, the Ark, story dungeons), so no quest can
-- be broken. Tenants of colony deeds can be hurt but are not brought back
-- here: their deed already does that.

local osbmLiving = {
  civilianTeam = {type = "passive", team = 1},
  checkInterval = 2,
  calmDownAfter = 30,
  watchRange = 60,
  alarmRange = 50,
  extraChance = 0.6,
  extraLimit = 40
}

local function osbmPosition()
  return mcontroller.position()
end

local function osbmEligible()
  if config.getParameter("uniqueId") then return false end
  if recruitable and recruitable.ownerUuid and recruitable.ownerUuid() then return false end
  if world.getProperty("ship.fuel") ~= nil then return false end
  if world.isTileProtected(osbmPosition()) then return false end
  return true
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
  local npcType = npc.npcType()
  if not (npcType:find("villager") or npcType:find("guard")) then return end
  if math.random() > osbmLiving.extraChance then return end
  local count = world.getProperty("osbm.extraNpcs") or 0
  if count >= osbmLiving.extraLimit then return end

  local base = storage.spawnPosition or osbmPosition()
  local side = math.random() < 0.5 and -1 or 1
  local target = {base[1] + side * (2 + math.random() * 4), base[2]}
  if type(findGroundPosition) == "function" then
    target = findGroundPosition(target, -6, 6)
    if not target then return end
  end
  local params = {scriptConfig = {osbmExtra = true}}
  if world.spawnNpc(target, npc.species(), npcType, npc.level(), nil, params) then
    world.setProperty("osbm.extraNpcs", count + 1)
  end
end

local osbmBaseInit = init
function init()
  osbmBaseInit()
  osbmLiving.eligible = osbmEligible()
  osbmLiving.timer = 0
  osbmLiving.lastPlayerNear = world.time()
  osbmLiving.lastAlarm = -math.huge
  if not osbmLiving.eligible then return end
  osbmMakeCivilian()
  if storage.osbmCivilian and not storage.osbmSeen then
    storage.osbmSeen = true
    osbmSpawnExtra()
  end
end

local osbmBaseUpdate = update
function update(dt)
  osbmBaseUpdate(dt)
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
  if not (osbmLiving.eligible and storage.osbmCivilian) then return end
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
    extra = config.getParameter("osbmExtra") and true or nil
  })
  world.setProperty("osbm.deadNpcs", dead)
end
