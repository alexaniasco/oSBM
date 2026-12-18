-- Landscape layouts for tall windows. Phones are wide and short, and a tall
-- window is shrunk until it fits the height, which made the inventory small.
-- Each window listed here is split at a height into a top and a bottom
-- section laid out side by side, each a complete framed panel: the top
-- section gets the bottom edge of the window's footer, the bottom section
-- the top edge of its header. The background is built from the game's own
-- images at load time.

local function image(path)
  local ok, result = pcall(assets.image, path)
  return ok and result or nil
end

-- A blank image of the given size, from any image.
local function blank(from, width, height)
  return from:subImage({0, 0}, {1, 1}):process(string.format("?scalenearest=%d;%d?multiply=00000000", width, height))
end

-- Stacks footer, body and header (bottom to top) and copies pane rows
-- [from, to) into `canvas` at canvas row `at`. Image rows count from the
-- bottom, like pane coordinates.
local function copyPaneRows(canvas, pieces, from, to, x, at)
  local base = 0  -- pane y of the current piece's bottom row
  for _, piece in ipairs(pieces) do
    local size = piece:size()
    local lo, hi = math.max(from, base), math.min(to, base + size[2])
    if hi > lo then
      canvas:copyInto({x, at + lo - from}, piece:subImage({0, lo - base}, {size[1], hi - lo}))
    end
    base = base + size[2]
  end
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

-- Rows of drop shadow under the window art: translucent bottom rows of the
-- footer, measured down its middle column.
local function shadowRows(footer)
  local size = footer:size()
  local rows = 0
  while rows < size[2] and (footer:get(size[1] // 2, rows)[4] or 255) < 128 do
    rows = rows + 1
  end
  return rows
end

local function landscapeBackground(background, layout, out)
  local pieces, sources = {}, {}
  for _, key in ipairs({"fileFooter", "fileBody", "fileHeader"}) do
    if background[key] then
      local piece = image(background[key])
      if not piece then return nil end
      pieces[#pieces + 1] = piece
      sources[key] = piece
    end
  end
  local header, footer = sources.fileHeader, sources.fileFooter
  if not (header and footer and sources.fileBody) then return nil end
  local width, total = pieces[1]:size()[1], 0
  for _, piece in ipairs(pieces) do
    if piece:size()[1] ~= width then return nil end
    total = total + piece:size()[2]
  end

  local split = layout.split
  -- Both columns end up the same height: the left one is the window from
  -- the split up plus a bottom cap, the right one the window below the
  -- split plus a top cap. Each cap is at least as tall as the layout asks
  -- (footer art keeps its drop shadow below the border, so its cap must
  -- reach past it); the column that would be shorter gets a taller cap.
  local leftRows, rightRows = total - split, split
  local height = math.max(leftRows + layout.footerCap, rightRows + layout.headerCap)
  local leftCap, rightCap = height - leftRows, height - rightRows
  local headerRows, footerRows = header:size()[2], footer:size()[2]
  if leftCap > footerRows or rightCap > headerRows then return nil end

  local column = contentWidth(sources.fileBody)
  local canvas = blank(header, column + width, height)
  -- The art's drop shadow and transparent margin (below and to the right)
  -- are cut off, so the whole window is panel and it can be drawn larger.
  local trim = shadowRows(footer)
  local fullWidth = column + column + 1
  -- left column: bottom edge of the footer, then the window from the split up
  canvas:copyInto({0, 0}, footer:subImage({0, 0}, {width, leftCap}))
  copyPaneRows(canvas, pieces, split, total, 0, leftCap)
  -- right column: the window below the split, then the top edge of the header
  copyPaneRows(canvas, pieces, 0, split, column, 0)
  canvas:copyInto({column, split}, header:subImage({0, headerRows - rightCap}, {width, rightCap}))

  canvas = canvas:subImage({0, trim}, {fullWidth, height - trim})
  height = height - trim

  -- Written as a header (so the window title still draws over the left
  -- column's original header) and a body.
  local bodyHeight = height - headerRows
  local files = {
    fileBody = out .. ".body.png",
    fileHeader = out .. ".header.png",
  }
  assets.add(files.fileBody, canvas:subImage({0, 0}, {fullWidth, bodyHeight}))
  assets.add(files.fileHeader, canvas:subImage({0, bodyHeight}, {fullWidth, headerRows}))
  return {
    split = split, total = total, height = height, column = column,
    leftShift = leftCap - trim - split,  -- pane y offset of the top section
    rightShift = -trim,                  -- and of the bottom section
    background = files,
    pinTopRight = layout.pinTopRight or {},
    preferredScale = layout.preferredScale,
  }
end

local layouts = {
  {
    config = "/interface/windowconfig/playerinventory.config",
    -- just above the tab strip: the character, armor, stats, tech and pet
    -- panels go left, the tabs, grid and money right
    split = 140,
    -- rows of footer and header edge that close off each column: the
    -- footer's include its 8-row drop shadow, its border and a little frame
    footerCap = 12,
    headerCap = 4,
    -- widgets moved to the top-right corner of the combined window, with a
    -- nudge: the close button sits in the band above the tabs
    pinTopRight = {close = {0, 6}},
    -- as large as the screen allows: the window is now wide and short, so
    -- on a landscape phone it fills the height
    preferredScale = 64,
  },
}

local patchPath = "/interface/osbm/landscape/landscape.patch.lua"
for i, layout in ipairs(layouts) do
  local ok, config = pcall(assets.json, layout.config)
  local background = ok and config.paneLayout and config.paneLayout.background
  if background then
    local params = landscapeBackground(background, layout, string.format("/interface/osbm/landscape/background%d", i))
    if params then
      -- The patch script finds its parameters by the window's file name.
      local name = layout.config:match("([^/]+)$")
      assets.add("/interface/osbm/landscape/" .. name .. ".json", sb.printJson(params))
      assets.patch(layout.config, patchPath)
    else
      sb.logWarn("[osbm] landscape layout skipped for %s: unexpected background images", layout.config)
    end
  end
end

-- A plain hotbar for phones: every slot of the action bar in one row, all
-- the same size on a dark square, with none of the decorated frame (the
-- empty-hand L/R letters and locks are part of that frame). Hand pairs and
-- the tool slots are only told apart by a slightly wider gap. The layout
-- is computed here, with the transparent background that sizes the pane
-- and a selection frame spanning a hand pair; the patch on
-- actionbar.config applies it.
do
  -- topMargin: clear rows above the slots, off the screen's top edge
  local slot, pitch, groupGap, topMargin = 18, 19, 2, 4
  local cover = image("/interface/actionbar/actionbarcover.png")
  local select = image("/interface/actionbar/selectedslot-essential.png")
  if cover and select and cover:size()[1] == slot and select:size()[1] == slot + 2 then
    local positions, x, y = {}, 1, 1
    local function place(name)
      positions[name] = {x, y}
      x = x + pitch
    end
    local swapSize = 7
    positions.swapCustomBar = {x, y + (slot - swapSize) // 2}
    x = x + swapSize + groupGap
    for i = 1, 3 do
      place("customBar" .. i .. "L")
      place("customBar" .. i .. "R")
      x = x + groupGap
    end
    for i = 1, 4 do place("essentialBar" .. i) end
    for i = 4, 6 do
      x = x + groupGap
      place("customBar" .. i .. "L")
      place("customBar" .. i .. "R")
    end
    local pickupSize = 13
    x = x + groupGap
    positions.pickupToActionBar = {x, y + (slot - pickupSize) // 2}
    x = x + pickupSize + 1
    local height = slot + 2 + topMargin

    assets.add("/interface/osbm/actionbar/background.png", blank(cover, x, height))
    -- The essential slot's frame, widened across a hand pair.
    local frame = select:size()
    local half = frame[1] // 2
    local width = pitch + slot + 2
    local pair = blank(select, width, frame[2])
    pair:copyInto({0, 0}, select:subImage({0, 0}, {half, frame[2]}))
    for column = half, width - half - 1 do
      pair:copyInto({column, 0}, select:subImage({half - 1, 0}, {1, frame[2]}))
    end
    pair:copyInto({width - half, 0}, select:subImage({frame[1] - half, 0}, {half, frame[2]}))
    assets.add("/interface/osbm/actionbar/selectpair.png", pair)
    assets.add("/interface/osbm/actionbar/layout.json", sb.printJson(positions))
  end
end

-- Living villages: see /scripts/osbm/npcs/npctype.patch.lua.
for _, path in ipairs(assets.scan(".npctype")) do
  local ok, npcType = pcall(assets.json, path)
  if ok and type(npcType) == "table"
      and (type(npcType.scripts) == "table" or type(npcType.statusControllerSettings) == "table") then
    assets.patch(path, "/scripts/osbm/npcs/npctype.patch.lua")
  end
end

-- Creative menu cards (/interface/opensb/creative): a framed card, its
-- hover and pressed overlays, and a blank image.
do
  local from = image("/interface/opensb/shaders/body.png")
  if from then
    local width, height = 83, 39
    local function card(fill, border)
      local img = blank(from, width, height)
      for x = 0, width - 1 do
        for y = 0, height - 1 do
          local edge = x == 0 or y == 0 or x == width - 1 or y == height - 1
          local color = edge and border or fill
          if color then img:set(x, y, color) end
        end
      end
      return img
    end
    assets.add("/interface/osbm/creative/card.png", card({18, 22, 32, 215}, {62, 74, 96, 255}))
    assets.add("/interface/osbm/creative/cardhover.png", card({255, 255, 255, 22}, {130, 200, 255, 255}))
    assets.add("/interface/osbm/creative/cardpress.png", card({130, 200, 255, 60}, {170, 225, 255, 255}))
    assets.add("/interface/osbm/creative/blank.png", blank(from, width, height))
  end
end

-- Weapons wreck buildings: see /scripts/osbm/projectiles/explosion.patch.lua.
do
  local function hasExplosion(path)
    local ok, bytes = pcall(assets.bytes, path)
    return ok and type(bytes) == "string" and bytes:find('"explosion"', 1, true) ~= nil
  end
  for _, extension in ipairs({".projectile", ".config"}) do
    for _, path in ipairs(assets.scan("/projectiles/", extension)) do
      if hasExplosion(path) then
        assets.patch(path, "/scripts/osbm/projectiles/explosion.patch.lua")
      end
    end
  end
end

-- Quick menu (/interface/osbm/quickmenu.config): pill-shaped buttons in the
-- game's grey palette, with a dark round badge on the left for the icon,
-- and the icons themselves taken from the game's main bar art.
do
  local from = image("/interface/escmenu/escbutton.png")
  if from then
    local width, height = 176, 24
    local radius = (height - 1) / 2
    local cy = (height - 1) / 2
    local badgeX, badgeRadius = 11.5, 11.5
    local function capsuleDistance(x, y)
      local dx = math.max(0, math.abs(x - (width - 1) / 2) - ((width - 1) / 2 - radius))
      return math.sqrt(dx * dx + (y - cy) * (y - cy))
    end
    local function pill(fill, border, badge)
      local img = blank(from, width, height)
      for x = 0, width - 1 do
        for y = 0, height - 1 do
          local d = capsuleDistance(x, y)
          if d <= radius + 0.25 then
            local color = fill
            if d > radius - 1.25 then
              color = border
            elseif y > height - 5 and d < radius - 1.25 then
              -- A lighter band along the top, like the game's buttons.
              color = {math.min(255, fill[1] + 14), math.min(255, fill[2] + 14), math.min(255, fill[3] + 14), fill[4]}
            end
            local bx = x - badgeX
            local bd = math.sqrt(bx * bx + (y - cy) * (y - cy))
            if bd <= badgeRadius then
              color = bd > badgeRadius - 1 and border or badge
            end
            img:set(x, y, color)
          end
        end
      end
      return img
    end
    assets.add("/interface/osbm/quickmenu/pill.png", pill({38, 38, 38, 255}, {128, 128, 128, 255}, {20, 20, 20, 255}))
    assets.add("/interface/osbm/quickmenu/pillhover.png", pill({74, 78, 82, 255}, {190, 190, 190, 255}, {28, 28, 28, 255}))
    assets.add("/interface/osbm/quickmenu/pillpress.png", pill({98, 104, 108, 255}, {220, 220, 220, 255}, {34, 34, 34, 255}))

    -- Icons: the first (top) frame of the main bar strips. Image rows
    -- count from the bottom, so the top frame starts at height - frame.
    local function frame(path, size)
      local img = image(path)
      if not img then return nil end
      local s = img:size()
      return img:subImage({0, s[2] - size}, {size, size})
    end
    local function icon(name, img)
      if img then assets.add("/interface/osbm/quickmenu/" .. name .. ".png", img) end
    end
    -- The main bar icons sit in a square button frame (black and grey
    -- rims on a dark fill); clear those colours so only the drawing is
    -- left on the round badge, whose own dark fill hides the difference.
    local frameColors = {
      {0, 0, 0}, {38, 38, 38}, {81, 84, 87}, {80, 79, 91}
    }
    local function unframe(img)
      if not img then return nil end
      local s = img:size()
      for x = 0, s[1] - 1 do
        for y = 0, s[2] - 1 do
          local c = img:get(x, y)
          if (c[4] or 255) > 0 then
            for _, f in ipairs(frameColors) do
              if c[1] == f[1] and c[2] == f[2] and c[3] == f[3] then
                img:set(x, y, {0, 0, 0, 0})
                break
              end
            end
          end
        end
      end
      return img
    end
    icon("crafting", unframe(image("/interface/craftingbutton.png")))
    icon("codex", unframe(image("/interface/codex.png")))
    icon("collections", unframe(frame("/interface/collections.png", 18)))
    icon("manipulator", unframe(frame("/interface/mmupgrade.png", 18)))
    -- The songbook icon has a thicker frame: keep just the book inside it.
    local songbook = image("/interface/songbook/iconSongbook.png")
    icon("songbook", songbook and songbook:subImage({6, 6}, {10, 12}))
    icon("options", image("/items/generic/crafting/cog.png"))
    icon("close", image("/interface/x.png"))
  end
end
