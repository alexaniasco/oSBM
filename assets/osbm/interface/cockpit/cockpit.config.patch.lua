-- Touch screens have no right click, which the navigation console uses to
-- travel to the system, planet or location under the cursor. Add a travel
-- button at the bottom of the map that does the same for the last place tapped
-- (see /interface/osbm/cockpit/travel.lua).
function patch(config)
  if type(config.gui) ~= "table" or type(config.scripts) ~= "table" then return config end
  config.gui.osbmTravel = {
    type = "button",
    base = "/interface/cockpit/jumpbutton.png:inactive",
    hover = "/interface/cockpit/jumpbutton.png:hover",
    pressed = "/interface/cockpit/jumpbutton.png:hover",
    disabledImage = "/interface/cockpit/jumpbutton.png:inactive?multiply=ffffff60",
    -- bottom center of the map: the planet, system and object info boxes
    -- open beside the selection and cover the right-hand corners
    position = {174, 26},
    caption = "Travel",
    callback = "osbmTravel",
    zlevel = 10
  }
  config.scriptWidgetCallbacks = config.scriptWidgetCallbacks or {}
  table.insert(config.scriptWidgetCallbacks, "osbmTravel")
  table.insert(config.scripts, "/interface/osbm/cockpit/travel.lua")
  return config
end
