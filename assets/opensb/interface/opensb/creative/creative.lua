-- Mobile creative menu: every registered item in a scrolling grid of cards,
-- filtered by category and name. Only usable while the player is an admin
-- (/admin).
--
-- The grid is virtual: the scroll area holds a small pool of cards plus two
-- spacers that give it the height of the whole list, and the cards are moved
-- to (and filled for) the rows in view as it scrolls. A widget per item would
-- mean thousands of them.

local CATEGORIES = {
  weapons = {activeitem = true},
  armor = {headarmor = true, chestarmor = true, legsarmor = true, backarmor = true},
  tools = {miningtool = true, flashlight = true, wiretool = true, beamminingtool = true, harvestingtool = true,
           tillingtool = true, paintingbeamtool = true, inspectiontool = true, instrument = true, thrownitem = true},
  blocks = {material = true, liquid = true},
  objects = {object = true},
  consumables = {consumable = true},
}
-- Types that never stack: "full stack" gives a single one of these.
local UNSTACKABLE = {activeitem = true, headarmor = true, chestarmor = true, legsarmor = true, backarmor = true,
  miningtool = true, flashlight = true, wiretool = true, beamminingtool = true, harvestingtool = true,
  tillingtool = true, paintingbeamtool = true, inspectiontool = true, instrument = true, augmentitem = true}

local allItems = {}   -- {name, type}
local filtered = {}
local category = "all"
local search = ""
local fullStack = false
local selectedButton

local GRID = "grid"
local COLUMNS = 3
local TOP_PAD = 2
local poolSize, rowHeight, columnWidth = 18, 41, 85
local gridHeight = 170
local shownFirstRow = nil   -- first row the pool shows; nil forces a redraw
local cardItem = {}         -- pool card -> index in `filtered`
local scrollToTop = 0       -- updates left to keep the list at its top

local function inCategory(entry)
  if category == "all" then return true end
  local set = CATEGORIES[category]
  if set then return set[entry.type] == true end
  -- "misc": anything no other category claims
  for _, other in pairs(CATEGORIES) do
    if other[entry.type] then return false end
  end
  return true
end

local BLANK = "/interface/osbm/creative/blank.png"
-- Where each part of a card sits relative to the card (creative.config).
local partOffsets = {
  cardBack = {0, 0}, card = {0, 0}, icon = {19, 19}, slot = {10, 10}, name = {38, 35}, kind = {38, 3},
}
local ICON_BOX = 32
local RARITY_COLORS = {
  common = {225, 225, 225}, uncommon = {120, 225, 110}, rare = {100, 175, 255},
  legendary = {200, 120, 255}, essential = {255, 210, 90},
}
local KIND_NAMES = {
  activeitem = "Arma / equipo", headarmor = "Casco", chestarmor = "Pechera", legsarmor = "Piernas",
  backarmor = "Espalda", material = "Bloque", liquid = "Liquido", object = "Objeto",
  consumable = "Consumible", miningtool = "Herramienta", flashlight = "Linterna", wiretool = "Herramienta",
  beamminingtool = "Herramienta", harvestingtool = "Herramienta", tillingtool = "Herramienta",
  paintingbeamtool = "Herramienta", inspectiontool = "Herramienta", instrument = "Instrumento",
  thrownitem = "Arrojable", augmentitem = "Mejora", currency = "Moneda", blueprint = "Plano",
  codex = "Codice", generic = "Material",
}

-- Display data for an item: big icon path (nil if the icon is not a single
-- image), name and rarity. Cached, built only for the items actually shown.
local displayCache = {}
local function display(entry)
  local cached = displayCache[entry.name]
  if cached then return cached end
  local info = {name = entry.name, color = RARITY_COLORS.common}
  local ok, itemConfig = pcall(root.itemConfig, entry.name)
  if ok and itemConfig and itemConfig.config then
    local cfg = itemConfig.config
    info.name = cfg.shortdescription or entry.name
    info.color = RARITY_COLORS[tostring(cfg.rarity or "common"):lower()] or RARITY_COLORS.common
    local icon = cfg.inventoryIcon
    if type(icon) == "string" and icon ~= "" then
      if icon:sub(1, 1) ~= "/" then icon = (itemConfig.directory or "/") .. icon end
      local okSize, size = pcall(root.imageSize, icon)
      if okSize and size and size[1] > 0 and size[2] > 0 then
        local scale = math.min(ICON_BOX / size[1], ICON_BOX / size[2])
        -- Written with integers: "%.3f" follows the device locale and gives
        -- "0,500" on a Spanish phone, which the image directive rejects.
        local milli = math.floor(scale * 1000 + 0.5)
        info.icon = string.format("%s?scalenearest=%d.%03d", icon, milli // 1000, milli % 1000)
      end
    end
  end
  info.name = info.name:gsub("%^[^;]*;", "")
  if #info.name > 24 then info.name = info.name:sub(1, 23) .. "." end
  displayCache[entry.name] = info
  return info
end

local function w(name)
  return GRID .. "." .. name
end

local function rowCount()
  return math.ceil(#filtered / COLUMNS)
end

-- Total content height: never less than the area, so short lists start at
-- the top instead of being pushed down by the scroll area.
local function contentHeight()
  return math.max(gridHeight, rowCount() * rowHeight + TOP_PAD)
end

local function fillCard(j, index, x, y)
  local entry = index and filtered[index]
  -- A broken (modded) item must not stop the rest of the grid drawing.
  local info = entry and display(entry)
  cardItem[j] = entry and index or nil
  for _, part in ipairs({"cardBack", "card", "icon", "slot", "name", "kind"}) do
    local offset = partOffsets[part]
    widget.setPosition(w(part .. j), {x + offset[1], y + offset[2]})
  end
  widget.setVisible(w("cardBack" .. j), entry ~= nil)
  widget.setVisible(w("card" .. j), entry ~= nil)
  widget.setImage(w("icon" .. j), info and info.icon or BLANK)
  widget.setVisible(w("slot" .. j), info ~= nil and info.icon == nil)
  pcall(widget.setItemSlotItem, w("slot" .. j), (info and not info.icon) and {name = entry.name, count = 1} or nil)
  widget.setText(w("name" .. j), info and info.name or "")
  if info then widget.setFontColor(w("name" .. j), info.color) end
  widget.setText(w("kind" .. j), entry and (KIND_NAMES[entry.type] or "Varios") or "")
end

-- Moves the pool onto the rows in view, if they changed.
local function layoutGrid(force)
  local height = contentHeight()
  local offset = widget.getScrollOffset(GRID) or {0, 0}
  local viewTop = offset[2] + gridHeight
  local firstRow = math.max(0, math.floor((height - TOP_PAD - viewTop) / rowHeight))
  if not force and firstRow == shownFirstRow then return end
  shownFirstRow = firstRow
  for j = 1, poolSize do
    local row = firstRow + math.floor((j - 1) / COLUMNS)
    local column = (j - 1) % COLUMNS
    local index = row * COLUMNS + column + 1
    local y = height - TOP_PAD - (row + 1) * rowHeight + 2
    fillCard(j, index <= #filtered and index or nil, column * columnWidth, math.max(0, y))
  end
end

local function resizeGrid()
  local height = contentHeight()
  local spacer = root.imageSize(BLANK)
  widget.setPosition(w("spacerBottom"), {0, 0})
  widget.setPosition(w("spacerTop"), {0, height - spacer[2]})
end

local function refilter()
  filtered = {}
  for _, entry in ipairs(allItems) do
    if inCategory(entry) and (search == "" or entry.lower:find(search, 1, true)) then
      filtered[#filtered + 1] = entry
    end
  end
  widget.setText("count", string.format("%d items", #filtered))
  resizeGrid()
  scrollToTop = 3
  layoutGrid(true)
end

local function setStatus(text)
  widget.setText("status", text or "")
end

local function highlightCategory(id)
  if selectedButton then widget.setFontColor(selectedButton, {255, 255, 255}) end
  selectedButton = "cat_" .. id
  widget.setFontColor(selectedButton, {120, 255, 120})
end

function init()
  poolSize = config.getParameter("poolSize", poolSize)
  rowHeight = config.getParameter("rowHeight", rowHeight)
  columnWidth = config.getParameter("columnWidth", columnWidth)
  gridHeight = (widget.getSize(GRID) or {0, gridHeight})[2]
  for _, name in ipairs(root.allItems()) do
    local ok, itemType = pcall(root.itemType, name)
    if ok and itemType then
      allItems[#allItems + 1] = {name = name, lower = name:lower(), type = itemType}
    end
  end
  highlightCategory(category)
  refilter()
  if not player.isAdmin() then setStatus("^red;Requiere modo admin (/admin)") end
end

function update(dt)
  -- Losing admin closes the menu.
  if not player.isAdmin() then pane.dismiss() end
  if scrollToTop > 0 then
    -- A new list starts at its top. The scroll area learns its new height
    -- on its own update, so repeat this for a few updates.
    local max = widget.getMaxScrollPosition(GRID) or {0, 0}
    widget.setScrollOffset(GRID, {0, max[2]})
    scrollToTop = scrollToTop - 1
  end
  layoutGrid(false)
end

function selectCategory(_, data)
  category = data or "all"
  highlightCategory(category)
  refilter()
end

function searchChanged()
  search = (widget.getText("search") or ""):lower()
  refilter()
end

function clearSearch()
  widget.setText("search", "")
  searchChanged()
end

function toggleQty()
  fullStack = not fullStack
  widget.setText("qty", fullStack and "Pila" or "x1")
end

function cardClick(widgetName, data)
  if not player.isAdmin() then
    setStatus("^red;Requiere modo admin (/admin)")
    return
  end
  local card = tonumber(data) or tonumber(widgetName:match("(%d+)$"))
  local index = card and cardItem[card]
  local entry = index and filtered[index]
  if not entry then return end
  local count = 1
  if fullStack and not UNSTACKABLE[entry.type] then
    local ok, itemConfig = pcall(root.itemConfig, entry.name)
    count = ok and itemConfig and itemConfig.config.maxStack or 1000
  end
  player.giveItem({name = entry.name, count = count})
  setStatus(string.format("+%d %s", count, display(entry).name))
end
