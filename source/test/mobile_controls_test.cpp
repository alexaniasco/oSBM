#include "gtest/gtest.h"
#include "StarFile.hpp"
#include <chrono>
#include <thread>
#include "mobile/StarMobileControls.hpp"
// Isolate input mapping from the launcher's localisation and host services.
namespace Star {
String launcherTextStatic(String const&, String const& fallback) { return fallback; }
KeyMod noMods() { return KeyMod::NoMod; }
}
using namespace Star;

TEST(MobileControls, MenusReleaseHeldKeysAndUsePointerInputWithoutOverlay) {
  Vec2U size{1000, 500};
  MobileTouchInputAdapter adapter(&size);
  MobileTouchConfig config;
  config.enabled = true;
  config.directTouchGestures = false;
  adapter.setConfig(config);
  MobileTouchElement button;
  button.id = "test-button";
  button.position = {0.5f, 0.5f};
  button.action.kind = MobileTouchActionKind::Key;
  button.action.key = Key::W;
  adapter.setElements({button});
  SDL_Event down{};
  down.type = SDL_EVENT_FINGER_DOWN;
  down.tfinger.fingerID = 1;
  down.tfinger.x = 0.5f; down.tfinger.y = 0.5f;
  adapter.beginFrame();
  ASSERT_TRUE(adapter.processSdlEvent(down));
  adapter.endFrame();
  List<InputEvent> events;
  adapter.appendGeneratedEvents(events);
  ASSERT_TRUE(events.any([](auto const& e) { return e.template is<KeyDownEvent>(); }));

  adapter.beginFrame();
  adapter.setGameplayActive(false);
  adapter.appendGeneratedEvents(events);
  EXPECT_FALSE(adapter.overlayEnabled());
  EXPECT_TRUE(adapter.processSdlEvent(down));
  EXPECT_TRUE(events.any([](auto const& e) { return e.template is<KeyUpEvent>(); }));
  adapter.setGameplayActive(true);
  EXPECT_TRUE(adapter.overlayEnabled());
}

TEST(MobileControls, MenuTapsIgnoreGameplaySettingsAndKeepScaledReleasePosition) {
  for (bool revamped : {true, false}) {
    for (bool enabled : {true, false}) {
      Vec2U size{2200, 1200};
      Vec2U renderSize{1000, 500};
      SafeAreaInsets safeArea{100, 100, 100, 100};
      MobileTouchInputAdapter adapter(&size, &renderSize, nullptr, &safeArea);
      MobileTouchConfig config;
      config.revamped = revamped;
      config.enabled = enabled;
      config.directTouchGestures = enabled;
      config.directTouchGestureMode = DirectTouchGestureMode::Touchpad;
      config.directTouchSingleAction = keyAction(Key::W);
      adapter.setConfig(config);
      adapter.setGameplayActive(false);
      MobileTouchElement button;
      button.id = "hidden-button";
      button.position = {0.5f, 0.5f};
      button.action = keyAction(Key::Space);
      adapter.setElements({button});
      EXPECT_FALSE(adapter.overlayEnabled());

      auto finger = [&](SDL_EventType type, float x) {
        adapter.beginFrame();
        SDL_Event event{};
        event.type = type;
        event.tfinger.fingerID = 1;
        event.tfinger.x = x;
        event.tfinger.y = 0.5f;
        EXPECT_TRUE(adapter.processSdlEvent(event));
        adapter.endFrame();
        List<InputEvent> events;
        adapter.appendGeneratedEvents(events);
        return events;
      };
      auto events = finger(SDL_EVENT_FINGER_DOWN, 0.5f);
      ASSERT_EQ(2u, events.size());
      EXPECT_EQ(Vec2F(500, 250), events[0].get<MouseMoveEvent>().mousePosition);
      auto down = events[1].get<MouseButtonDownEvent>();
      EXPECT_EQ(MouseButton::Left, down.mouseButton);
      EXPECT_EQ(Vec2F(500, 250), down.mousePosition);

      events = finger(SDL_EVENT_FINGER_MOTION, 0.75f);
      ASSERT_EQ(1u, events.size());
      EXPECT_EQ(Vec2F(775, 250), events[0].get<MouseMoveEvent>().mousePosition);
      events = finger(SDL_EVENT_FINGER_UP, 0.75f);
      ASSERT_EQ(2u, events.size());
      EXPECT_EQ(Vec2F(775, 250), events[0].get<MouseMoveEvent>().mousePosition);
      auto up = events[1].get<MouseButtonUpEvent>();
      EXPECT_EQ(MouseButton::Left, up.mouseButton);
      EXPECT_EQ(Vec2F(775, 250), up.mousePosition);

      adapter.beginFrame();
      adapter.endFrame();
      events.clear();
      adapter.appendGeneratedEvents(events);
      EXPECT_TRUE(events.empty());
    }
  }
}

TEST(MobileControls, GameplayDoesNotOverrideDisabledTouchPreference) {
  Vec2U size{1000, 500};
  MobileTouchInputAdapter adapter(&size);
  MobileTouchConfig config;
  config.enabled = false;
  adapter.setConfig(config);
  adapter.setGameplayActive(false);
  adapter.setGameplayActive(true);
  EXPECT_FALSE(adapter.overlayEnabled());
  SDL_Event event{};
  event.type = SDL_EVENT_FINGER_DOWN;
  EXPECT_FALSE(adapter.processSdlEvent(event));
}

TEST(MobileControls, MenuPointerReleasesOnCancelAndGameplayTransition) {
  for (bool enterGameplay : {true, false}) {
    Vec2U size{1000, 500};
    MobileTouchInputAdapter adapter(&size);
    adapter.setGameplayActive(false);
    SDL_Event event{};
    event.type = SDL_EVENT_FINGER_DOWN;
    event.tfinger.fingerID = 1;
    event.tfinger.x = event.tfinger.y = 0.5f;
    adapter.beginFrame();
    ASSERT_TRUE(adapter.processSdlEvent(event));
    List<InputEvent> events;
    adapter.appendGeneratedEvents(events);
    adapter.beginFrame();
    if (enterGameplay)
      adapter.setGameplayActive(true);
    else
      adapter.cancelAll();
    events.clear();
    adapter.appendGeneratedEvents(events);
    ASSERT_EQ(1u, events.size());
    EXPECT_EQ(MouseButton::Left, events[0].get<MouseButtonUpEvent>().mouseButton);
    adapter.beginFrame();
    event.type = SDL_EVENT_FINGER_UP;
    adapter.processSdlEvent(event);
    events.clear();
    adapter.appendGeneratedEvents(events);
    EXPECT_TRUE(events.empty());
    EXPECT_EQ(enterGameplay, adapter.overlayEnabled());
  }
}

TEST(MobileControls, MouseSynthesizedFingersDoNotDuplicatePointerInput) {
  Vec2U size{1000, 500};
  MobileTouchInputAdapter adapter(&size);
  adapter.setGameplayActive(false);
  SDL_Event event{};
  event.type = SDL_EVENT_FINGER_DOWN;
  event.tfinger.touchID = SDL_MOUSE_TOUCHID;
  event.tfinger.fingerID = 1;
  event.tfinger.x = event.tfinger.y = 0.5f;
  adapter.beginFrame();
  EXPECT_FALSE(adapter.processSdlEvent(event));
  List<InputEvent> events;
  adapter.appendGeneratedEvents(events);
  EXPECT_TRUE(events.empty());
}

TEST(MobileControls, TouchpadCanAimWhileAnotherFingerHoldsAttack) {
  Vec2U size{1000, 500};
  MobileTouchInputAdapter adapter(&size);
  MobileTouchConfig config;
  config.directTouchGestures = true;
  config.directTouchGestureMode = DirectTouchGestureMode::Touchpad;
  config.directTouchSingleAction = noneAction();
  config.directTouchTwoFingerAction = noneAction();
  adapter.setConfig(config);
  MobileTouchElement attack;
  attack.id = "attack";
  attack.kind = MobileTouchElementKind::Button;
  attack.position = {0.2f, 0.5f};
  attack.action = mouseAction(MouseButton::Left);
  adapter.setElements({attack});

  auto finger = [&](SDL_EventType type, SDL_FingerID id, float x) {
    SDL_Event event{};
    event.type = type;
    event.tfinger.fingerID = id;
    event.tfinger.x = x;
    event.tfinger.y = 0.5f;
    return adapter.processSdlEvent(event);
  };
  auto events = [&]() {
    List<InputEvent> result;
    adapter.appendGeneratedEvents(result);
    return result;
  };
  adapter.beginFrame();
  EXPECT_TRUE(finger(SDL_EVENT_FINGER_DOWN, 1, 0.7f));
  EXPECT_FALSE(events().any([](auto const& e) { return e.template is<MouseButtonDownEvent>(); }));
  EXPECT_TRUE(finger(SDL_EVENT_FINGER_DOWN, 2, 0.2f));
  EXPECT_TRUE(finger(SDL_EVENT_FINGER_MOTION, 1, 0.8f));
  auto held = events();
  EXPECT_TRUE(held.any([](auto const& e) { return e.template is<MouseButtonDownEvent>(); }));
  EXPECT_FALSE(held.any([](auto const& e) { return e.template is<MouseButtonUpEvent>(); }));
  adapter.beginFrame();
  EXPECT_TRUE(finger(SDL_EVENT_FINGER_UP, 2, 0.2f));
  EXPECT_TRUE(events().any([](auto const& e) { return e.template is<MouseButtonUpEvent>(); }));
  EXPECT_TRUE(finger(SDL_EVENT_FINGER_MOTION, 1, 0.9f));
  EXPECT_FALSE(events().any([](auto const& e) { return e.template is<MouseButtonDownEvent>(); }));
  EXPECT_TRUE(finger(SDL_EVENT_FINGER_UP, 1, 0.9f));
}

TEST(MobileControls, CancelReleasesHeldMacroExactlyOnce) {
  Vec2U size{1000, 500};
  MobileTouchInputAdapter adapter(&size);
  MobileTouchConfig config;
  config.directTouchGestures = false;
  adapter.setConfig(config);
  MobileTouchElement button;
  button.id = "macro";
  button.kind = MobileTouchElementKind::Button;
  button.position = {0.5f, 0.5f};
  button.action = macroAction({Key::W, Key::Space}, false);
  adapter.setElements({button});
  SDL_Event event{};
  event.type = SDL_EVENT_FINGER_DOWN;
  event.tfinger.fingerID = 1;
  event.tfinger.x = event.tfinger.y = 0.5f;
  adapter.beginFrame();
  ASSERT_TRUE(adapter.processSdlEvent(event));
  adapter.beginFrame();
  adapter.cancelAll();
  List<InputEvent> released;
  adapter.appendGeneratedEvents(released);
  EXPECT_EQ(2u, released.size());
  EXPECT_TRUE(released.all([](auto const& e) { return e.template is<KeyUpEvent>(); }));
  adapter.beginFrame();
  adapter.cancelAll();
  released.clear();
  adapter.appendGeneratedEvents(released);
  EXPECT_TRUE(released.empty());
}

TEST(MobileControls, RevampedAndLegacyLayoutsKeepIndependentCustomizations) {
  auto legacy = defaultTouchElements(false);
  legacy.front().position = {0.3f, 0.4f};
  auto revamped = defaultTouchElements();
  revamped.front().position = {0.6f, 0.7f};
  Json config = JsonObject{{"touch", JsonObject{
    {"layout", "revamped"}, {"elements", jsonFromTouchElements(legacy)},
    {"revampedLayoutVersion", RevampedTouchLayoutVersion},
    {"revampedElements", jsonFromTouchElements(revamped)}}}};
  auto modern = touchElementsFromConfig(config);
  EXPECT_EQ(revamped.front().position, modern.front().position);
  EXPECT_EQ(revamped.front().sprite, modern.front().sprite);
  config = JsonObject{{"touch", JsonObject{{"layout", "legacy"}, {"elements", jsonFromTouchElements(legacy)}}}};
  EXPECT_EQ(legacy.front().position, touchElementsFromConfig(config).front().position);
  EXPECT_TRUE(touchElementsFromConfig(config).front().sprite.empty());
  // An existing install selects the new default without overwriting old data.
  config = JsonObject{{"touch", JsonObject{{"elements", jsonFromTouchElements(legacy)}}}};
  EXPECT_EQ(defaultTouchElements().front().position, touchElementsFromConfig(config).front().position);
}

TEST(MobileControls, OlderRevampedLayoutIsReplacedByNewDefaults) {
  auto saved = defaultTouchElements();
  for (auto& element : saved) {
    element.enabled = true;
    element.position = {0.5f, 0.5f};
  }
  Json config = JsonObject{{"touch", JsonObject{
    {"layout", "revamped"}, {"revampedElements", jsonFromTouchElements(saved)}}}};
  auto elements = touchElementsFromConfig(config);
  auto defaults = defaultTouchElements();
  ASSERT_EQ(defaults.size(), elements.size());
  for (size_t i = 0; i < defaults.size(); ++i) {
    EXPECT_EQ(defaults[i].position, elements[i].position) << defaults[i].id.utf8Ptr();
    EXPECT_EQ(defaults[i].enabled, elements[i].enabled) << defaults[i].id.utf8Ptr();
  }
}

TEST(MobileControls, DefaultRevampedLayoutHasNoDuplicateEnabledActions) {
  // Each enabled button maps to a distinct action, so no control is shown twice.
  List<String> seen;
  for (auto const& element : defaultTouchElements()) {
    if (!element.enabled || element.kind != MobileTouchElementKind::Button)
      continue;
    String key = jsonFromTouchAction(element.action).repr();
    EXPECT_FALSE(seen.contains(key)) << element.id.utf8Ptr();
    seen.append(key);
  }
}

namespace {
struct TouchDriver {
  Vec2U size{1000, 500};
  MobileTouchInputAdapter adapter{&size};
  List<InputEvent> finger(SDL_EventType type, int id, float x, float y = 0.5f) {
    adapter.beginFrame();
    SDL_Event e{};
    e.type = type; e.tfinger.fingerID = id; e.tfinger.x = x; e.tfinger.y = y;
    adapter.processSdlEvent(e);
    adapter.endFrame();
    List<InputEvent> result;
    adapter.appendGeneratedEvents(result);
    return result;
  }
};
}

TEST(MobileControls, AimCyclesAllFourModesAndReleasesEachHand) {
  TouchDriver d;
  MobileTouchConfig config;
  config.directTouchGestures = false;
  d.adapter.setConfig(config);
  MobileTouchElement cycle;
  cycle.id = "mode"; cycle.position = {0.2f, 0.5f};
  cycle.action.kind = MobileTouchActionKind::TouchAimModeCycle;
  cycle.pressMode = MobileTouchPressMode::SinglePress;
  MobileTouchElement aim;
  aim.id = "aim"; aim.position = {0.75f, 0.5f}; aim.kind = MobileTouchElementKind::AimJoystick;
  d.adapter.setElements({cycle, aim});
  bool left = false, right = false;
  auto track = [&](List<InputEvent> const& events) {
    for (auto const& e : events) {
      if (auto down = e.ptr<MouseButtonDownEvent>())
        (down->mouseButton == MouseButton::Left ? left : right) = true;
      if (auto up = e.ptr<MouseButtonUpEvent>())
        (up->mouseButton == MouseButton::Left ? left : right) = false;
    }
  };
  track(d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.78f));
  EXPECT_TRUE(left); EXPECT_FALSE(right);
  for (unsigned mode = 1; mode <= 4; ++mode) {
    track(d.finger(SDL_EVENT_FINGER_DOWN, 2, 0.2f));
    track(d.finger(SDL_EVENT_FINGER_UP, 2, 0.2f));
    EXPECT_EQ(mode % 4 == 0 || mode % 4 == 2, left);
    EXPECT_EQ(mode % 4 == 1 || mode % 4 == 2, right);
  }
  track(d.finger(SDL_EVENT_FINGER_CANCELED, 1, 0.78f));
  EXPECT_FALSE(left); EXPECT_FALSE(right);
}

TEST(MobileControls, OpeningWindowsReleasesHiddenControlsAndUsesPointerInput) {
  TouchDriver d;
  MobileTouchConfig config;
  config.directTouchGestures = false;
  d.adapter.setConfig(config);
  MobileTouchElement attack;
  attack.id = "attack"; attack.position = {0.8f, 0.5f};
  attack.action = mouseAction(MouseButton::Right);
  attack.hideWhenWindowsOpen = true;
  d.adapter.setElements({attack});
  auto events = d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.8f);
  ASSERT_TRUE(events.any([](auto const& e) { return e.template is<MouseButtonDownEvent>(); }));
  d.adapter.beginFrame();
  d.adapter.setInterfaceObstructed(true);
  d.adapter.appendGeneratedEvents(events);
  EXPECT_TRUE(events.any([](auto const& e) { return e.template is<MouseButtonUpEvent>(); }));
  events = d.finger(SDL_EVENT_FINGER_DOWN, 2, 0.8f);
  ASSERT_FALSE(events.empty());
  for (auto const& e : events)
    if (auto down = e.template ptr<MouseButtonDownEvent>())
      EXPECT_EQ(MouseButton::Left, down->mouseButton);
  d.adapter.beginFrame();
  d.adapter.setInterfaceObstructed(false);
  events.clear();
  d.adapter.appendGeneratedEvents(events);
  EXPECT_TRUE(events.any([](auto const& e) { return e.template is<MouseButtonUpEvent>(); }));
}

TEST(MobileControls, LegacyAimStickDoesNotAutoAttack) {
  TouchDriver d;
  MobileTouchConfig config;
  config.revamped = false;
  config.directTouchGestures = false;
  d.adapter.setConfig(config);
  MobileTouchElement aim;
  aim.id = "aim"; aim.position = {0.75f, 0.5f}; aim.kind = MobileTouchElementKind::AimJoystick;
  d.adapter.setElements({aim});
  auto events = d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.78f);
  EXPECT_FALSE(events.any([](auto const& e) { return e.template is<MouseButtonDownEvent>(); }));
}

TEST(MobileControls, WalkToggleDoesNotShiftClickInventoryAndResumesAfterwards) {
  TouchDriver d;
  MobileTouchElement walk;
  walk.id = "walk"; walk.position = {0.2f, 0.5f};
  walk.action = keyAction(Key::LShift); walk.pressMode = MobileTouchPressMode::Toggle;
  d.adapter.setElements({walk});
  auto events = d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.2f);
  EXPECT_TRUE(events.any([](auto const& e) { return e.template is<KeyDownEvent>(); }));
  d.finger(SDL_EVENT_FINGER_UP, 1, 0.2f);
  d.adapter.beginFrame();
  d.adapter.setInterfaceObstructed(true);
  events.clear();
  d.adapter.appendGeneratedEvents(events);
  EXPECT_TRUE(events.any([](auto const& e) { return e.template is<KeyUpEvent>(); }));
  d.adapter.beginFrame();
  d.adapter.setInterfaceObstructed(false);
  events.clear();
  d.adapter.appendGeneratedEvents(events);
  EXPECT_TRUE(events.any([](auto const& e) { return e.template is<KeyDownEvent>(); }));
  events = d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.2f);
  EXPECT_TRUE(events.any([](auto const& e) { return e.template is<KeyUpEvent>(); }));
}

TEST(MobileControls, SpriteButtonCornersTakePriorityOverSticks) {
  TouchDriver d;
  MobileTouchElement stick;
  stick.id = "stick"; stick.position = {0.5f, 0.5f}; stick.kind = MobileTouchElementKind::Joystick;
  MobileTouchElement button;
  button.id = "button"; button.position = {0.5f, 0.5f}; button.action = keyAction(Key::Space);
  d.adapter.setElements({stick, button});
  auto events = d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.522f, 0.544f);
  ASSERT_TRUE(events.any([](auto const& e) {
    auto key = e.template ptr<KeyDownEvent>();
    return key && key->key == Key::Space;
  }));
}

TEST(MobileControls, OverlappingRoundButtonsPickTheNearest) {
  TouchDriver d;
  MobileTouchElement first;
  first.id = "first"; first.position = {0.50f, 0.5f}; first.action = keyAction(Key::Space);
  MobileTouchElement second;
  second.id = "second"; second.position = {0.54f, 0.5f}; second.action = keyAction(Key::E);
  d.adapter.setElements({first, second});
  // Within both touch circles, but closer to the second button.
  auto events = d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.53f);
  EXPECT_TRUE(events.any([](auto const& e) {
    auto key = e.template ptr<KeyDownEvent>();
    return key && key->key == Key::E;
  }));
  EXPECT_FALSE(events.any([](auto const& e) {
    auto key = e.template ptr<KeyDownEvent>();
    return key && key->key == Key::Space;
  }));
}

TEST(MobileControls, VisibilityCycleReleasesAttacksAndRetainsRestoreButton) {
  TouchDriver d;
  MobileTouchConfig config;
  config.directTouchGestures = false;
  d.adapter.setConfig(config);
  MobileTouchElement visibility;
  visibility.id = "hide"; visibility.position = {0.2f, 0.5f};
  visibility.action.kind = MobileTouchActionKind::OverlayVisibilityCycle;
  visibility.pressMode = MobileTouchPressMode::SinglePress;
  MobileTouchElement attack;
  attack.id = "attack"; attack.position = {0.8f, 0.5f}; attack.action = mouseAction(MouseButton::Right);
  d.adapter.setElements({visibility, attack});
  d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.8f);
  auto events = d.finger(SDL_EVENT_FINGER_DOWN, 2, 0.2f);
  EXPECT_TRUE(events.any([](auto const& e) { return e.template is<MouseButtonUpEvent>(); }));
  d.finger(SDL_EVENT_FINGER_UP, 2, 0.2f);
  events = d.finger(SDL_EVENT_FINGER_DOWN, 3, 0.8f);
  EXPECT_FALSE(events.any([](auto const& e) { return e.template is<MouseButtonDownEvent>(); }));
  for (unsigned phase = 0; phase < 2; ++phase) {
    events = d.finger(SDL_EVENT_FINGER_DOWN, 2, 0.2f);
    EXPECT_TRUE(events.any([](auto const& e) {
      auto key = e.template ptr<KeyDownEvent>();
      return key && key->key == Key::F1;
    }));
    d.finger(SDL_EVENT_FINGER_UP, 2, 0.2f);
  }
  events = d.finger(SDL_EVENT_FINGER_DOWN, 4, 0.8f);
  EXPECT_TRUE(events.any([](auto const& e) { return e.template is<MouseButtonDownEvent>(); }));
}

TEST(MobileControls, RevampedMovementStickDoesNotFireOnTap) {
  TouchDriver d;
  MobileTouchElement stick;
  stick.id = "stick"; stick.position = {0.5f, 0.5f}; stick.kind = MobileTouchElementKind::Joystick;
  d.adapter.setElements({stick});
  d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.5f);
  auto events = d.finger(SDL_EVENT_FINGER_UP, 1, 0.5f);
  EXPECT_FALSE(events.any([](auto const& e) { return e.template is<MouseButtonDownEvent>(); }));
}

TEST(MobileControls, BundledSpritesExistForAllModesAndPressStates) {
  String assets = File::relativeTo(File::dirName(__FILE__), "../../assets");
  EXPECT_TRUE(File::isFile(File::relativeTo(assets, "osbm/controls/joystick_base.png")));
  for (auto const& element : defaultTouchElements()) {
    for (unsigned mode = 0; mode < 4; ++mode) {
      for (bool held : {false, true}) {
        auto path = touchElementSprite(element, held, mode, mode % 2);
        EXPECT_TRUE(File::isFile(File::relativeTo(assets, path))) << path.utf8Ptr();
      }
    }
  }
}

TEST(MobileControls, BodyTechDoubleTapsWhileMovementStickIsHeld) {
  TouchDriver d;
  MobileTouchElement stick;
  stick.id = "stick"; stick.position = {0.3f, 0.5f}; stick.kind = MobileTouchElementKind::Joystick;
  MobileTouchElement dash;
  dash.id = "dash"; dash.position = {0.8f, 0.5f}; dash.action.kind = MobileTouchActionKind::BodyTech;
  d.adapter.setElements({stick, dash});
  auto events = d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.27f);
  ASSERT_TRUE(events.any([](auto const& e) {
    auto down = e.template ptr<KeyDownEvent>();
    return down && down->key == Key::A;
  }));
  events = d.finger(SDL_EVENT_FINGER_DOWN, 2, 0.8f);
  EXPECT_TRUE(events.any([](auto const& e) { return e.template is<KeyUpEvent>(); }));
  EXPECT_FALSE(events.any([](auto const& e) { return e.template is<KeyDownEvent>(); }));
  unsigned presses = 0;
  auto countPresses = [&](List<InputEvent> const& batch) {
    for (auto const& e : batch)
      if (auto key = e.ptr<KeyDownEvent>()) {
        EXPECT_EQ(Key::A, key->key);
        ++presses;
      }
  };
  countPresses(events);
  for (unsigned i = 0; i < 12; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
    d.adapter.beginFrame();
    d.adapter.endFrame();
    events.clear();
    d.adapter.appendGeneratedEvents(events);
    countPresses(events);
  }
  // Two taps, followed by restoring the stick's continuous movement.
  EXPECT_GE(presses, 3u);
  d.adapter.cancelAll();
}

TEST(MobileControls, BodyTechUsesFacingDirectionWhenStanding) {
  TouchDriver d;
  d.adapter.setFacingLeft(true);
  MobileTouchElement dash;
  dash.id = "dash"; dash.position = {0.8f, 0.5f}; dash.action.kind = MobileTouchActionKind::BodyTech;
  d.adapter.setElements({dash});
  auto events = d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.8f);
  std::this_thread::sleep_for(std::chrono::milliseconds(65));
  d.adapter.beginFrame();
  d.adapter.endFrame();
  d.adapter.appendGeneratedEvents(events);
  EXPECT_TRUE(events.any([](auto const& e) {
    auto key = e.template ptr<KeyDownEvent>();
    return key && key->key == Key::A;
  }));
}

TEST(MobileControls, HudVisibilityUsesHostActionWithoutDependingOnKeyBindings) {
  TouchDriver d;
  MobileTouchElement visibility;
  visibility.id = "hide"; visibility.position = {0.2f, 0.5f};
  visibility.action.kind = MobileTouchActionKind::OverlayVisibilityCycle;
  d.adapter.setElements({visibility});
  std::vector<bool> requests;
  d.adapter.setHudVisibilityHandler([&](bool visible) { requests.push_back(visible); });
  for (unsigned phase = 0; phase < 3; ++phase) {
    auto events = d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.2f);
    EXPECT_FALSE(events.any([](auto const& e) { return e.template is<KeyDownEvent>(); }));
    d.finger(SDL_EVENT_FINGER_UP, 1, 0.2f);
  }
  ASSERT_EQ(2u, requests.size());
  EXPECT_FALSE(requests[0]);
  EXPECT_TRUE(requests[1]);
}

TEST(MobileControls, BodyTechKeepsTapEdgesOnSeparateSlowFramesAndStopsForWindows) {
  TouchDriver d;
  MobileTouchElement dash;
  dash.id = "dash"; dash.position = {0.8f, 0.5f}; dash.action.kind = MobileTouchActionKind::BodyTech;
  dash.hideWhenWindowsOpen = true;
  d.adapter.setElements({dash});
  d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.8f);
  for (unsigned phase = 0; phase < 4; ++phase) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    d.adapter.beginFrame(); d.adapter.endFrame();
    List<InputEvent> events;
    d.adapter.appendGeneratedEvents(events);
    unsigned edges = 0;
    for (auto const& event : events) {
      if (event.is<KeyDownEvent>()) { EXPECT_EQ(0u, phase % 2); ++edges; }
      if (event.is<KeyUpEvent>()) { EXPECT_EQ(1u, phase % 2); ++edges; }
    }
    EXPECT_EQ(1u, edges);
  }
  d.finger(SDL_EVENT_FINGER_UP, 1, 0.8f);
  d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.8f);
  std::this_thread::sleep_for(std::chrono::milliseconds(65));
  d.adapter.beginFrame(); d.adapter.endFrame();
  List<InputEvent> events;
  d.adapter.appendGeneratedEvents(events);
  d.adapter.setInterfaceObstructed(true);
  events.clear(); d.adapter.appendGeneratedEvents(events);
  EXPECT_TRUE(events.any([](auto const& e) { return e.template is<KeyUpEvent>(); }));
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  d.adapter.beginFrame(); d.adapter.endFrame();
  events.clear(); d.adapter.appendGeneratedEvents(events);
  EXPECT_TRUE(events.empty());
}

TEST(MobileControls, GameplayTapHidesTheCursorWhereItWas) {
  TouchDriver d;
  MobileTouchConfig config;
  config.directTouchGestures = true;
  config.directTouchGestureMode = DirectTouchGestureMode::Touchscreen;
  d.adapter.setConfig(config);
  d.adapter.setElements({});
  d.adapter.setGameplayActive(true);
  d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.5f, 0.05f);
  auto events = d.finger(SDL_EVENT_FINGER_UP, 1, 0.5f, 0.05f);
  ASSERT_FALSE(events.empty());
  auto move = events.last().ptr<MouseMoveEvent>();
  ASSERT_TRUE(move);
  EXPECT_FALSE(move->cursorVisible);
  // Kept at the finger, so the aim does not turn.
  EXPECT_EQ(Vec2F(500, 475), move->mousePosition);

  // With a window open the cursor stays where the finger left it.
  d.adapter.setInterfaceObstructed(true);
  d.finger(SDL_EVENT_FINGER_DOWN, 2, 0.5f, 0.05f);
  events = d.finger(SDL_EVENT_FINGER_UP, 2, 0.5f, 0.05f);
  EXPECT_FALSE(events.any([](auto const& e) {
    auto m = e.template ptr<MouseMoveEvent>();
    return m && !m->cursorVisible;
  }));
}

TEST(MobileControls, WindowsSitAboveTheControlsTheyCover) {
  TouchDriver d;
  MobileTouchElement jump;
  jump.id = "jump"; jump.position = {0.2f, 0.5f};
  jump.action = keyAction(Key::Space);
  MobileTouchElement far;
  far.id = "far"; far.position = {0.8f, 0.5f};
  far.action = keyAction(Key::E);
  d.adapter.setElements({jump, far});
  auto pressed = [](List<InputEvent> const& events, Key key) {
    return events.any([key](auto const& e) {
      auto down = e.template ptr<KeyDownEvent>();
      return down && down->key == key;
    });
  };

  // A window over the left button (input space: y up): its touches go to
  // the window, while a button clear of it still works.
  d.adapter.setWindowRects({RectF(100, 150, 300, 350)});
  EXPECT_FALSE(pressed(d.finger(SDL_EVENT_FINGER_DOWN, 1, 0.2f), Key::Space));
  d.finger(SDL_EVENT_FINGER_UP, 1, 0.2f);
  EXPECT_TRUE(pressed(d.finger(SDL_EVENT_FINGER_DOWN, 2, 0.8f), Key::E));
  d.finger(SDL_EVENT_FINGER_UP, 2, 0.8f);

  // Closed again: the button is back.
  d.adapter.setWindowRects({});
  EXPECT_TRUE(pressed(d.finger(SDL_EVENT_FINGER_DOWN, 3, 0.2f), Key::Space));
}
