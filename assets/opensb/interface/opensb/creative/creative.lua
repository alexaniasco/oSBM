-- Mobile creative menu: every registered item in a paged grid, filtered by
-- category and name. Only usable while the player is an admin (/admin).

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
local page = 1
local perPage = 1
local fullStack = false
local selectedButton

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

local function pageCount()
  return math.max(1, math.ceil(#filtered / perPage))
end

local BLANK = "/interface/osbm/creative/blank.png"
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
        info.icon = string.format("%s?scalenearest=%.3f", icon, scale)
      end
    end
  end
  info.name = info.name:gsub("%^[^;]*;", "")
  if #info.name > 24 then info.name = info.name:sub(1, 23) .. "." end
  displayCache[entry.name] = info
  return info
end

local function refreshPage()
  page = math.max(1, math.min(page, pageCount()))
  local first = (page - 1) * perPage
  for i = 1, perPage do
    local entry = filtered[first + i]
    -- A broken (modded) item must not stop the rest of the page drawing.
    local info = entry and display(entry)
    widget.setVisible("cardBack" .. i, entry ~= nil)
    widget.setVisible("card" .. i, entry ~= nil)
    widget.setImage("icon" .. i, info and info.icon or BLANK)
    widget.setVisible("slot" .. i, info ~= nil and info.icon == nil)
    pcall(widget.setItemSlotItem, "slot" .. i, (info and not info.icon) and {name = entry.name, count = 1} or nil)
    widget.setText("name" .. i, info and info.name or "")
    if info then widget.setFontColor("name" .. i, info.color) end
    widget.setText("kind" .. i, entry and (KIND_NAMES[entry.type] or "Varios") or "")
  end
  widget.setText("page", string.format("%d/%d", page, pageCount()))
end

local function refilter()
  filtered = {}
  for _, entry in ipairs(allItems) do
    if inCategory(entry) and (search == "" or entry.lower:find(search, 1, true)) then
      filtered[#filtered + 1] = entry
    end
  end
  page = 1
  refreshPage()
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
  perPage = config.getParameter("slotCount", 12)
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

function prevPage()
  page = page > 1 and page - 1 or pageCount()
  refreshPage()
end

function nextPage()
  page = page < pageCount() and page + 1 or 1
  refreshPage()
end

function cardClick(widgetName, data)
  if not player.isAdmin() then
    setStatus("^red;Requiere modo admin (/admin)")
    return
  end
  local index = tonumber(data) or tonumber(widgetName:match("(%d+)$"))
  local entry = index and filtered[(page - 1) * perPage + index]
  if not entry then return end
  local count = 1
  if fullStack and not UNSTACKABLE[entry.type] then
    local ok, itemConfig = pcall(root.itemConfig, entry.name)
    count = ok and itemConfig and itemConfig.config.maxStack or 1000
  end
  player.giveItem({name = entry.name, count = count})
  setStatus(string.format("+%d %s", count, display(entry).name))
end
