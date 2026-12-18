#pragma once

#include "StarJson.hpp"
#include "StarVector.hpp"

#include <algorithm>
#include <cmath>

namespace Star {

// Leave room for the mobile HUD's corner buttons without overriding the
// player's UI scale. Smaller windows may need a smaller hotbar.
inline float mobileHotbarScale(float windowWidth, float barWidth) {
  if (barWidth <= 0)
    return 1.0f;
  float margins = std::min(96.0f, windowWidth * 0.4f);
  float scale = std::clamp((windowWidth - margins) / barWidth, 0.1f, 1.0f);
  // Limit texture variants while a desktop window is dragged between sizes.
  return std::max(0.1f, std::floor(scale * 64.0f) / 64.0f);
}

inline Vec2I mobileHotbarOffset(float windowWidth, float fullBarWidth) {
  // Below the player HUD, center within the area to the left of the right
  // corner buttons (8-unit left inset, 88-unit right inset).
  return windowWidth < fullBarWidth + 320 ? Vec2I{-40, -100} : Vec2I{};
}

// Largest render scale not above `scale` that maps one art pixel to a whole
// number of screen pixels at this interface scale, so nearest-neighbour
// sampling draws every pixel the same size. Falls back to the exact scale
// when aligning would shrink it by more than 15% (very small windows).
inline float pixelAlignedScale(float scale, float interfaceScale) {
  if (interfaceScale <= 0.0f || scale <= 0.0f)
    return scale;
  float aligned = std::floor(scale * interfaceScale + 0.001f) / interfaceScale;
  return aligned >= scale * 0.85f ? aligned : scale;
}

// Render scale for a window pane (paneSize, in interface units) so it fits on
// a screen of windowSize interface units. Stock panes are drawn for a fixed
// pixel size; on a wide phone a readable interface size leaves the tallest
// ones (character creation, cockpit, crafting) running off the screen.
// Panes are drawn at `preferred` (windows a little larger than the HUD on
// phones, for legibility) when they fit; larger ones shrink just enough,
// pixel-aligned when that costs little, and never below MinMobileWindowScale
// where text stops being legible (such a pane is clamped to the top-left).
constexpr float MinMobileWindowScale = 0.5f;
constexpr float MobileWindowPreferredScale = 1.2f;
// Windows that fill the screen keep this fraction of its smaller side clear
// at each edge.
constexpr float MobileWindowMarginFraction = 0.05f;

inline float mobileWindowFitScale(Vec2F windowSize, Vec2F paneSize, float interfaceScale, float preferred = 1.0f, bool align = true) {
  if (paneSize[0] <= 0 || paneSize[1] <= 0 || windowSize[0] <= 0 || windowSize[1] <= 0)
    return 1.0f;
  float fit = std::min(windowSize[0] / paneSize[0], windowSize[1] / paneSize[1]);
  if (fit >= preferred)
    return preferred;
  // Quantize so a pane that resizes by a pixel doesn't change scale every frame.
  float scale = std::max(MinMobileWindowScale, std::floor(fit * 64.0f) / 64.0f);
  if (!align)
    return scale;
  float aligned = pixelAlignedScale(scale, interfaceScale);
  // Aligning must not shrink a pane that fits at its normal size.
  return scale >= 1.0f ? std::max(1.0f, aligned) : aligned;
}

struct MobileHotbarPlacement {
  float scale;
  Vec2I offset;
};

// Place the enlarged hotbar in the top band between the player HUD (which
// ends leftInset units from the left edge) and the corner buttons
// (rightInset units from the right edge). Shrinking it a little to stay in
// that band keeps the play area clear; dropping it below the corner widgets
// puts it a third of the way down a phone screen, over the player. That
// fallback is only used when the band is far too narrow for a readable bar.
inline MobileHotbarPlacement mobileHotbarPlacement(float windowWidth, float fullBarWidth, float leftInset, float rightInset = 88.0f) {
  constexpr float MinTopBandScale = 0.7f;
  if (fullBarWidth <= 0)
    return {1.0f, {}};
  float fit = (windowWidth - leftInset - rightInset) / fullBarWidth;
  if (fit < MinTopBandScale)
    return {mobileHotbarScale(windowWidth, fullBarWidth), mobileHotbarOffset(windowWidth, fullBarWidth)};
  float scale = std::min(1.0f, std::floor(fit * 64.0f) / 64.0f);
  float width = fullBarWidth * scale;
  float left = (windowWidth - width) / 2.0f;
  float shift = 0.0f;
  if (left < leftInset)
    shift = leftInset - left;
  else if (left + width > windowWidth - rightInset)
    shift = (windowWidth - rightInset) - (left + width);
  return {scale, Vec2I{(int)std::ceil(shift), 0}};
}

// Scale the asset-space layout before constructing widgets. Rendering and hit
// testing then use the same ordinary widget geometry, including item slots.
inline Json scaleHudLayout(Json const& value, float factor) {
  if (value.type() != Json::Type::Object)
    return value;
  JsonObject result;
  for (auto const& pair : value.toObject()) {
    auto const& key = pair.first;
    auto const& child = pair.second;
    bool image = key == "file" || key == "fileBody" || key == "fileHeader" || key == "fileFooter"
        || key == "base" || key == "hover" || key == "pressed" || key == "baseImageChecked"
        || key == "hoverImageChecked" || key == "backingImage" || key == "background" || key == "inner"
        || key == "begin" || key == "end";
    bool vector = key == "position" || key == "size" || key == "pressedOffset"
        || key == "actionBarSelectOffset" || key == "countMidAnchor";
    auto number = [](Json const& v) { return v.type() == Json::Type::Int || v.type() == Json::Type::Float; };
    if (image && child.type() == Json::Type::String && child.toString().beginsWith("/")) {
      result[key] = child.toString() + strf("?scalenearest={}", factor);
    } else if (vector && child.type() == Json::Type::Array && child.toArray().size() == 2
        && number(child.get(0)) && number(child.get(1))) {
      result[key] = JsonArray{(int)std::round(child.get(0).toFloat() * factor), (int)std::round(child.get(1).toFloat() * factor)};
    } else if (key == "itemScale" && number(child)) {
      result[key] = child.toFloat() * factor;
    } else if (key == "fontSize" && number(child)) {
      result[key] = std::max(1, (int)std::round(child.toFloat() * factor));
    } else {
      result[key] = scaleHudLayout(child, factor);
    }
  }
  return result;
}

}
