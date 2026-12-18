-- oSBM: draws an NPC bigger or smaller (/scripts/osbm/npcs/living.lua
-- scales its body to match). The scale comes from the effect's config.
function init()
  local scale = config.getParameter("scale", 1)
  effect.setParentDirectives(string.format("scalenearest=%.3f", scale))
end

function update(dt)
end
