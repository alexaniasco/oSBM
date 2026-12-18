-- Landscape layouts for tall windows. Phones are wide and short, and a tall
-- window is shrunk until it fits the height, which made the inventory small.
-- Each window listed here is split at a height into a top and a bottom
-- section and laid out side by side; the background is rebuilt the same way
-- from the game's own images at load time.

local function image(path)
  local ok, result = pcall(assets.image, path)
  return ok and result or nil
end

-- Stacks footer, body and header (bottom to top) and returns the strip of
-- pane rows [from, to) as an image. Image rows count from the bottom, like
-- pane coordinates.
local function paneStrip(pieces, from, to)
  local width, total = pieces[1]:size()[1], 0
  for _, piece in ipairs(pieces) do total = total + piece:size()[2] end
  local strip = pieces[1]:subImage({0, 0}, {width, 1}):process(string.format("?scalenearest=1;%d", to - from))
  local base = 0  -- pane y (from the bottom) of the current piece's bottom row
  for _, piece in ipairs(pieces) do
    local h = piece:size()[2]
    local lo, hi = math.max(from, base), math.min(to, base + h)
    if hi > lo then
      local part = piece:subImage({0, lo - base}, {width, hi - lo})
      strip:copyInto({0, lo - from}, part)
    end
    base = base + h
  end
  return strip
end

-- Where the right column starts: on the left column's opaque right border,
-- so the two share one border line. Window images keep a translucent shadow
-- strip and a transparent margin past that border.
local function contentWidth(img)
  local size = img:size()
  for x = size[1] - 1, 0, -1 do
    for y = 0, size[2] - 1, math.max(1, size[2] // 16) do
      -- (a fully opaque color comes back without its alpha entry)
      if (img:get(x, y)[4] or 255) >= 128 then return x end
    end
  end
  return size[1]
end

-- Builds a background twice as wide: the top section (from `split` up) on
-- the left and the bottom section on the right, both `height` tall. Written
-- as a header (so the window title still draws) and a body image.
local function landscapeBackground(background, split, out)
  local pieces = {}
  for _, key in ipairs({"fileFooter", "fileBody", "fileHeader"}) do
    if background[key] then
      local piece = image(background[key])
      if not piece then return nil end
      pieces[#pieces + 1] = piece
    end
  end
  if #pieces == 0 then return nil end
  local width, total = pieces[1]:size()[1], 0
  for _, piece in ipairs(pieces) do
    if piece:size()[1] ~= width then return nil end
    total = total + piece:size()[2]
  end
  local height = total - split
  local left = paneStrip(pieces, split, total)
  local right = paneStrip(pieces, 0, height)
  local column = contentWidth(pieces[#pieces > 1 and 2 or 1])
  local canvas = left:process("?scalenearest=2;1")
  canvas:copyInto({0, 0}, left)
  canvas:copyInto({column, 0}, right)
  local headerHeight = background.fileHeader and pieces[#pieces]:size()[2] or 0
  local bodyHeight = height - headerHeight
  local files = {fileBody = out .. ".body.png"}
  assets.add(files.fileBody, canvas:subImage({0, 0}, {width * 2, bodyHeight}))
  if headerHeight > 0 then
    files.fileHeader = out .. ".header.png"
    assets.add(files.fileHeader, canvas:subImage({0, bodyHeight}, {width * 2, headerHeight}))
  end
  return column, height, files
end

local layouts = {
  {
    config = "/interface/windowconfig/playerinventory.config",
    split = 137,
    -- widgets moved to the top-right corner of the combined window, with a
    -- nudge: the close button goes just above the trash slot
    pinTopRight = {close = {0, 9}},
    -- wide and short now, so it can grow on a phone (capped by the screen)
    preferredScale = 1.5,
  },
}

local patchPath = "/interface/osbm/landscape/landscape.patch.lua"
for i, layout in ipairs(layouts) do
  local ok, config = pcall(assets.json, layout.config)
  local background = ok and config.paneLayout and config.paneLayout.background
  if background then
    local out = string.format("/interface/osbm/landscape/background%d", i)
    local width, height, files = landscapeBackground(background, layout.split, out)
    if width then
      -- The patch script finds its parameters by the window's file name.
      local name = layout.config:match("([^/]+)$")
      assets.add("/interface/osbm/landscape/" .. name .. ".json", sb.printJson({split = layout.split,
        width = width, height = height, background = files, pinTopRight = layout.pinTopRight or {},
        preferredScale = layout.preferredScale}))
      assets.patch(layout.config, patchPath)
    else
      sb.logWarn("[osbm] landscape layout skipped for %s: background pieces differ", layout.config)
    end
  end
end
