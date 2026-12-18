-- Adds the living-villages script (/scripts/osbm/npcs/living.lua) after the
-- NPC's main script, in the same script context, to every NPC type that
-- runs the standard NPC script. Registered from /scripts/osbm/assets/postload.lua.
function patch(config)
  if type(config.scripts) ~= "table" then return config end
  for _, script in ipairs(config.scripts) do
    if script == "/scripts/osbm/npcs/living.lua" then return config end
  end
  table.insert(config.scripts, "/scripts/osbm/npcs/living.lua")
  return config
end
