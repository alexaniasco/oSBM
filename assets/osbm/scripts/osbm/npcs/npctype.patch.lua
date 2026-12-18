-- Living villages: NPC types that run the standard NPC script also run
-- /scripts/osbm/npcs/living.lua, and the standard NPC status script is
-- followed by /scripts/osbm/npcs/status.lua. Registered from
-- /scripts/osbm/assets/postload.lua.
local function append(list, entry, after)
  if type(list) ~= "table" then return end
  local found = false
  for _, value in ipairs(list) do
    if value == entry then return end
    if value == after then found = true end
  end
  if found then table.insert(list, entry) end
end

function patch(config)
  append(config.scripts, "/scripts/osbm/npcs/living.lua", "/npcs/bmain.lua")
  local status = config.statusControllerSettings
  if type(status) == "table" then
    append(status.primaryScriptSources, "/scripts/osbm/npcs/status.lua", "/stats/npc_primary.lua")
  end
  return config
end
