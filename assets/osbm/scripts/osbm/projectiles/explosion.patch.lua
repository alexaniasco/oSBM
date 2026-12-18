-- oSBM: weapons wreck buildings. Every "explosion" action (the tile damage
-- a projectile does where it hits) gets much stronger: small ones (bullets,
-- lasers, plasma) chip blocks away in a few shots, big ones (rockets,
-- grenades, bombs) blow holes through walls and the wall behind. Planets
-- are put back as they were when the player returns (WorldServer
-- osbmRestoreDestruction). Registered from /scripts/osbm/assets/postload.lua.
local SMALL_DAMAGE = 4
local BIG_DAMAGE = 16

local function boost(node, depth)
  if type(node) ~= "table" or depth > 12 then return end
  if node.action == "explosion" then
    local radius = tonumber(node.foregroundRadius) or 0
    if radius <= 1.5 then
      node.explosiveDamageAmount = math.max(tonumber(node.explosiveDamageAmount) or 0, SMALL_DAMAGE)
    else
      node.explosiveDamageAmount = math.max(tonumber(node.explosiveDamageAmount) or 0, BIG_DAMAGE)
      node.backgroundRadius = math.max(tonumber(node.backgroundRadius) or 0, radius * 0.6)
    end
  end
  for _, value in pairs(node) do
    boost(value, depth + 1)
  end
end

function patch(config)
  boost(config, 0)
  return config
end
