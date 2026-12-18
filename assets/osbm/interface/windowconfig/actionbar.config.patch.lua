-- Enlarge the hotbar for touch screens and let the engine fit it into the
-- top band beside the player HUD. Both use the pane's render scale (see
-- ActionBar::update) rather than resampled art, so pixels stay uniform.
--
-- It is also laid out as one plain row of equal slots (the layout comes
-- from /scripts/osbm/assets/postload.lua): no decorated frame, each slot
-- on a dark square whether it holds an item or not.
function patch(config)
  -- as large as the band beside the player HUD allows
  config.osbmRenderScale = 1.75
  config.osbmResponsive = true

  if type(assets) ~= "table" then return config end
  local ok, positions = pcall(assets.json, "/interface/osbm/actionbar/layout.json")
  local layout = config.paneLayout
  if not ok or not positions or not layout then return config end
  for name, widget in pairs(layout) do
    if type(widget) == "table" then
      local base = name:gsub("Overlay$", "")
      if positions[base] then
        widget.position = {positions[base][1], positions[base][2]}
      end
      if widget.type == "itemslot" then
        widget.backingImage = "/interface/actionbar/actionbarcover.png"
        widget.showBackingImageWhenEmpty = true
        widget.showBackingImageWhenFull = true
      end
    end
  end
  layout.background = {type = "background", fileHeader = "", fileFooter = "",
    fileBody = "/interface/osbm/actionbar/background.png"}
  if layout.customSelect then
    layout.customSelect.file = "/interface/osbm/actionbar/selectpair.png"
  end
  return config
end
