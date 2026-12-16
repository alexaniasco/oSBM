#include "../windowing/StarHudLayout.hpp"
#include "gtest/gtest.h"

using namespace Star;

TEST(HudLayoutTest, MobileHotbarFitsLargeUiScaleAndKeepsWidgetHitGeometry) {
  // FU on a 1000px viewport with 2x UI scale: the enlarged 450-unit
  // hotbar must leave the right corner buttons clear.
  float scale = mobileHotbarScale(1000.0f / 2.0f, 450.0f);
  EXPECT_NEAR(0.89f, scale, 0.01f);
  EXPECT_LE(450.0f * scale + 96.0f, 500.0f);
  EXPECT_EQ(1.0f, mobileHotbarScale(1280.0f / 1.44f, 450.0f));
  auto layout = scaleHudLayout(JsonObject{
    {"paneLayout", JsonObject{{"slot", JsonObject{
      {"position", JsonArray{20, 10}}, {"size", JsonArray{25, 25}},
      {"itemScale", 1.25f}, {"backingImage", "/slot.png?scalenearest=1.25"},
      {"callback", "customBar1L"}}}}}, {"countMidAnchor", JsonArray{12, -8}}}, scale);
  EXPECT_EQ(18, layout.query("paneLayout.slot.position[0]").toInt());
  EXPECT_EQ(22, layout.query("paneLayout.slot.size[0]").toInt());
  EXPECT_NEAR(1.25f * scale, layout.queryFloat("paneLayout.slot.itemScale"), 0.001f);
  EXPECT_EQ("customBar1L", layout.queryString("paneLayout.slot.callback"));
}

TEST(HudLayoutTest, NarrowLayoutClearsCornerButtonsAndWideLayoutStaysCentered) {
  auto offset = mobileHotbarOffset(500, 450);
  EXPECT_EQ(Vec2I(-40, -100), offset);
  float width = 450 * mobileHotbarScale(500, 450);
  float left = (500 - width) / 2 + offset[0];
  EXPECT_GE(left, 8);
  EXPECT_LE(left + width, 500 - 88);
  EXPECT_EQ(Vec2I(), mobileHotbarOffset(900, 450));
}

TEST(HudLayoutTest, NarrowLayoutStaysInTopBandBetweenHudAndCornerButtons) {
  // 1280x720 at 2x UI scale: 640 interface units, player HUD ends at 156.
  auto placement = mobileHotbarPlacement(640, 452, 156);
  EXPECT_LT(placement.scale, 1.0f);
  EXPECT_GE(placement.scale, 0.7f);
  EXPECT_EQ(0, placement.offset[1]);
  float width = 452 * placement.scale;
  float left = (640 - width) / 2 + placement.offset[0];
  EXPECT_GE(left, 156);
  EXPECT_LE(left + width, 640 - 88 + 0.5f);
  // Wide viewports keep the full-size bar, centered when it already clears the HUD.
  auto wide = mobileHotbarPlacement(1000, 452, 156);
  EXPECT_EQ(1.0f, wide.scale);
  EXPECT_EQ(Vec2I(), wide.offset);
  // A band far too narrow for a readable bar falls back to dropping below.
  auto tiny = mobileHotbarPlacement(400, 452, 156);
  EXPECT_EQ(mobileHotbarOffset(400, 452), tiny.offset);
}

TEST(HudLayoutTest, PixelAlignedScaleKeepsArtPixelsUniform) {
  // 1.5x HUD at UI scale 2 is exactly 3 screen pixels per art pixel.
  EXPECT_FLOAT_EQ(1.5f, pixelAlignedScale(1.5f, 2.0f));
  // At UI scale 3, 4.5px would alternate 4/5px: use 4px.
  EXPECT_FLOAT_EQ(4.0f / 3.0f, pixelAlignedScale(1.5f, 3.0f));
  // Fractional phone UI scales still land on whole screen pixels.
  EXPECT_FLOAT_EQ(3.0f / 2.16f, pixelAlignedScale(1.5f, 2.16f));
  // A fitted hotbar (1.25 * 0.875) at UI scale 2 snaps to 2px per art pixel.
  EXPECT_FLOAT_EQ(1.0f, pixelAlignedScale(1.25f * 0.875f, 2.0f));
  // Never shrink by more than 15% to align: keep the exact scale instead.
  EXPECT_FLOAT_EQ(0.875f, pixelAlignedScale(0.875f, 2.0f));
}

TEST(HudLayoutTest, WindowFitScaleShrinksOnlyPanesThatDoNotFit) {
  // 1920x1080 phone at the largest interface size (3x): 640x360 units.
  Vec2F phone(640, 360);
  // Character creation (346 tall) and small dialogs already fit.
  EXPECT_EQ(1.0f, mobileWindowFitScale(phone, Vec2F(300, 346), 3.0f));
  EXPECT_EQ(1.0f, mobileWindowFitScale(phone, Vec2F(200, 100), 3.0f));
  // A full-screen pane is not shrunk.
  EXPECT_EQ(1.0f, mobileWindowFitScale(phone, phone, 3.0f));
  // A 400-unit tall modded pane shrinks just enough to fit.
  float scale = mobileWindowFitScale(phone, Vec2F(300, 400), 3.0f);
  EXPECT_LT(scale, 1.0f);
  EXPECT_LE(400.0f * scale, 360.0f);
  EXPECT_GE(400.0f * scale, 360.0f * 0.95f);
  // Very large panes stop at the legibility floor.
  EXPECT_EQ(MinMobileWindowScale, mobileWindowFitScale(phone, Vec2F(2000, 2000), 1.0f));
  // Degenerate sizes are left alone.
  EXPECT_EQ(1.0f, mobileWindowFitScale(phone, Vec2F(0, 0), 3.0f));
}

TEST(HudLayoutTest, WindowFitScalePrefersWholeScreenPixelsWhenCheap) {
  // Fit 0.9 quantizes to 57/64. At 2x and 4x aligning to whole screen pixels
  // (0.5, 0.75) would shrink the pane by more than 15%, so it is not done.
  EXPECT_NEAR(0.890625f, mobileWindowFitScale(Vec2F(640, 360), Vec2F(300, 400), 2.0f), 0.0001f);
  EXPECT_NEAR(0.890625f, mobileWindowFitScale(Vec2F(360, 360), Vec2F(400, 400), 4.0f), 0.0001f);
  // At 10x the aligned scale (8 screen pixels per art pixel) is close enough.
  EXPECT_NEAR(0.8f, mobileWindowFitScale(Vec2F(330, 330), Vec2F(400, 400), 10.0f), 0.0001f);
}

TEST(HudLayoutTest, WindowFitScaleEnlargesPanesThatHaveRoom) {
  Vec2F phone(889, 400); // 1920x864 canvas at 2.16x
  // An inventory-sized pane is drawn at the preferred scale...
  EXPECT_EQ(MobileWindowPreferredScale, mobileWindowFitScale(phone, Vec2F(270, 300), 2.16f, MobileWindowPreferredScale));
  // ...a taller one only as large as still fits...
  float scale = mobileWindowFitScale(phone, Vec2F(300, 346), 2.16f, MobileWindowPreferredScale);
  EXPECT_GT(scale, 1.0f);
  EXPECT_LT(scale, MobileWindowPreferredScale);
  EXPECT_LE(346.0f * scale, 400.0f);
  // ...and one that does not fit at 1 still shrinks.
  EXPECT_LT(mobileWindowFitScale(phone, Vec2F(300, 450), 2.16f, MobileWindowPreferredScale), 1.0f);
}
