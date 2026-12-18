-- See /scripts/osbm/player/status.lua.
function patch(config)
  local status = config.statusControllerSettings
  if type(status) == "table" and type(status.primaryScriptSources) == "table" then
    table.insert(status.primaryScriptSources, "/scripts/osbm/player/status.lua")
  end
  return config
end
