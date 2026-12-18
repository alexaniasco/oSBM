-- Travel button for the navigation console on touch screens (added by the
-- oSBM cockpit.config patch; loaded after cockpit.lua, in the same script).
--
-- The console travels with a right click on what is under the cursor. A
-- tap leaves the cursor where it touched, but tapping this button moves it
-- onto the button, so the button replays a right click at the last place
-- tapped on the map, with the cursor reported there while the console
-- handles it. A change of view (zooming into a system or a planet, or out)
-- forgets that place, so the button never acts on something else that now
-- sits there.

local osbmTravelState = {lastTap = nil, mouseOverride = nil}

local osbmBaseInit = init
function init()
  osbmBaseInit()
  local state = self.state
  local baseSet = state.set
  state.set = function(fsm, ...)
    osbmTravelState.lastTap = nil
    return baseSet(fsm, ...)
  end
  widget.setButtonEnabled("osbmTravel", false)
  -- Follow a translation of the console, read from its own FTL jump button
  -- (translation mods patch the console after this one is added).
  local jumpCaption = config.getParameter("gui.jumpDialog.children.jump.caption")
  if jumpCaption == "Salto" or jumpCaption == "Saltar" then
    widget.setText("osbmTravel", "Viajar")
  end
end

local osbmBaseCanvasClick = canvasClickEvent
function canvasClickEvent(position, button, isButtonDown)
  if button == 0 and isButtonDown and widget.hasFocus("consoleScreenCanvas") and not widget.active("jumpDialog") then
    osbmTravelState.lastTap = position
  end
  return osbmBaseCanvasClick(position, button, isButtonDown)
end

local osbmBaseMousePosition = View.mousePosition
function View:mousePosition()
  if osbmTravelState.mouseOverride then
    return osbmTravelState.mouseOverride
  end
  return osbmBaseMousePosition(self)
end

local function osbmCanTravel()
  return osbmTravelState.lastTap ~= nil
    and not widget.active("jumpDialog")
    and contains(player.shipUpgrades().capabilities, "planetTravel")
    and not celestial.flying()
    and celestial.skyFlyingType() ~= "warp"
    and celestial.skyFlyingType() ~= "arriving"
end

function osbmTravel()
  if not osbmCanTravel() then
    pane.playSound(self.sounds.failTravel)
    return
  end
  osbmTravelState.mouseOverride = osbmTravelState.lastTap
  table.insert(self.clickEvents, {osbmTravelState.lastTap, 2, true})
end

local osbmBaseUpdate = update
function update(dt)
  osbmBaseUpdate(dt)
  osbmTravelState.mouseOverride = nil
  widget.setVisible("osbmTravel", not widget.active("jumpDialog"))
  widget.setButtonEnabled("osbmTravel", osbmCanTravel())
end
