-- Adds the oSBM living-villages world script (see
-- /scripts/osbm/worldserver/npcs.lua).
function patch(config)
  config.scriptContexts = config.scriptContexts or {}
  config.scriptContexts.osbmNpcs = {"/scripts/osbm/worldserver/npcs.lua"}
  return config
end
