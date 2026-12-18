-- Lays a tall window out side by side (see /scripts/osbm/assets/postload.lua):
-- widgets in the top section (y >= split) move to the left column, the rest
-- move right into the right column, and the background is replaced by the
-- combined image built at load time.
function patch(config, path)
  if type(assets) ~= "table" then return config end
  local name = path:match("([^/]+)$")
  local ok, params = pcall(assets.json, "/interface/osbm/landscape/" .. name .. ".json")
  if not ok or not params then return config end
  local layout = config.paneLayout or config.gui
  if not layout then return config end

  for widgetName, widget in pairs(layout) do
    if type(widget) == "table" and widget.type ~= "background" and widget.type ~= "panefeature" then
      local pos = widget.position or widget.rect
      if type(pos) == "table" and pos[2] then
        local dx, dy
        local pin = params.pinTopRight[widgetName]
        if pin then
          -- same distance from the top-right corner, nudged by `pin`
          dx, dy = params.column + (pin[1] or 0), params.height - params.total + (pin[2] or 0)
        elseif pos[2] >= params.split then
          dx, dy = 0, params.leftShift
        else
          dx, dy = params.column, params.rightShift or 0
        end
        pos[1] = pos[1] + dx
        pos[2] = pos[2] + dy
        if widget.rect and pos[4] then
          pos[3] = pos[3] + dx
          pos[4] = pos[4] + dy
        end
      end
    end
  end
  if params.preferredScale then
    layout.panefeature = layout.panefeature or {type = "panefeature"}
    layout.panefeature.mobilePreferredScale = params.preferredScale
  end
  layout.background = {type = "background", fileHeader = params.background.fileHeader,
    fileBody = params.background.fileBody}
  return config
end
