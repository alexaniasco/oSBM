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

local function refreshPage()
  page = math.max(1, math.min(page, pageCount()))
  local first = (page - 1) * perPage
  for i = 1, perPage do
    local entry = filtered[first + i]
    -- A broken (modded) item must not stop the rest of the page drawing.
    pcall(widget.setItemSlotItem, "slot" .. i, entry and {name = entry.name, count = 1} or nil)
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
  perPage = config.getParameter("slotCount", 117)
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

function slotClick(widgetName)
  if not player.isAdmin() then
    setStatus("^red;Requiere modo admin (/admin)")
    return
  end
  local index = tonumber(widgetName:match("(%d+)$"))
  local entry = index and filtered[(page - 1) * perPage + index]
  if not entry then return end
  local count = 1
  if fullStack and not UNSTACKABLE[entry.type] then
    local ok, itemConfig = pcall(root.itemConfig, entry.name)
    count = ok and itemConfig and itemConfig.config.maxStack or 1000
  end
  player.giveItem({name = entry.name, count = count})
  setStatus(string.format("+%d %s", count, entry.name))
end
