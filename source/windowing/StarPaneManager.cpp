#include "StarPaneManager.hpp"
#include "StarGameTypes.hpp"
#include "StarJsonExtra.hpp"
#include "StarAssets.hpp"
#include "StarRoot.hpp"
#include "StarLogging.hpp"
#include "StarTime.hpp"
#include "StarImageWidget.hpp"
#include "StarLabelWidget.hpp"
#include "StarPortraitWidget.hpp"
#include "StarImageStretchWidget.hpp"
#include "StarProgressWidget.hpp"
#include "StarFuelWidget.hpp"
#include "StarButtonWidget.hpp"
#include "StarScrollArea.hpp"
#include "StarSliderBar.hpp"
#include "StarTooltipLayout.hpp"
#include "StarHudLayout.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <typeinfo>

namespace Star {

namespace {
// Interface units a finger must travel before a touch becomes a swipe, and
// the time a still finger waits before it counts as a press.
float const TouchSwipeThreshold = 4.0f;
double const TouchSwipeHoldTime = 0.4;
}

EnumMap<PaneLayer> const PaneLayerNames{
  {PaneLayer::Tooltip, "Tooltip"},
  {PaneLayer::ModalWindow, "ModalWindow"},
  {PaneLayer::Window, "Window"},
  {PaneLayer::Hud, "Hud"},
  {PaneLayer::World, "World"}
};

PaneManager::PaneManager()
  : m_context(GuiContext::singletonPtr()), m_prevInterfaceScale(1) {
  auto assets = Root::singleton().assets();
  m_tooltipMouseoverRadius = assets->json("/panes.config:tooltipMouseoverRadius").toFloat();
  m_tooltipMouseOffset = jsonToVec2I(assets->json("/panes.config:tooltipMouseoverOffset"));
  m_tooltipShowTimer = GameTimer(assets->json("/panes.config:tooltipMouseoverTime").toFloat());
}

void PaneManager::displayPane(PaneLayer paneLayer, PanePtr const& pane, DismissCallback onDismiss) {
  if (!m_displayedPanes[paneLayer].insertFront(pane, std::move(onDismiss)).second)
    throw GuiException("Pane displayed twice in PaneManager::displayPane");
  ++m_displayedPanesVersion;

  if (!pane->hasDisplayed() && pane->anchor() == PaneAnchor::None)
    pane->setPosition(Vec2I((windowSize() - pane->size()) / 2) + pane->centerOffset()); // center it

  pane->displayed();
}

bool PaneManager::isDisplayed(PanePtr const& pane) const {
  for (auto const& layerPair : m_displayedPanes) {
    if (layerPair.second.contains(pane))
      return true;
  }

  return false;
}

void PaneManager::dismissPane(PanePtr const& pane) {
  if (!dismiss(pane))
    throw GuiException("No such pane in PaneManager::dismissPane");
}

void PaneManager::dismissAllPanes(Set<PaneLayer> const& paneLayers) {
  for (auto const& paneLayer : paneLayers) {
    for (auto const& panePair : copy(m_displayedPanes[paneLayer]))
      dismiss(panePair.first);
  }
}

void PaneManager::dismissAllPanes() {
  for (auto layerPair : copy(m_displayedPanes)) {
    for (auto const& panePair : layerPair.second)
      dismiss(panePair.first);
  }
}

PanePtr PaneManager::topPane(Set<PaneLayer> const& paneLayers) const {
  for (auto const& layerPair : m_displayedPanes) {
    if (paneLayers.contains(layerPair.first) && !layerPair.second.empty())
      return layerPair.second.firstKey();
  }
  return {};
}

PanePtr PaneManager::topPane() const {
  for (auto const& layerPair : m_displayedPanes) {
    if (!layerPair.second.empty())
      return layerPair.second.firstKey();
  }
  return {};
}

void PaneManager::bringToTop(PanePtr const& pane) {
  for (auto& layerPair : m_displayedPanes) {
    if (layerPair.second.contains(pane)) {
      layerPair.second.toFront(pane);
      return;
    }
  }

  throw GuiException("Pane was not displayed in PaneManager::bringToTop");
}

void PaneManager::bringPaneAdjacent(PanePtr const& anchor, PanePtr const& adjacent, int gap) {
#ifdef STAR_PLATFORM_MOBILE
  // Fit both at their normal window scale (an inventory that fills the
  // screen alone must leave room for the other), then shrink them together
  // until the pair fits side by side, and center the pair.
  m_pairedPaneScale.clear();
  m_pairedPaneScale[anchor.get()] = 0.0f;
  m_pairedPaneScale[adjacent.get()] = 0.0f;
  fitPaneToWindow(anchor);
  fitPaneToWindow(adjacent);
  if (anchor->anchor() == PaneAnchor::None && adjacent->anchor() == PaneAnchor::None) {
    Vec2F window(windowSize());
    float margin = std::max(8.0f, window.min() * MobileWindowMarginFraction);
    float anchorScale = anchor->renderScale();
    float adjacentScale = adjacent->renderScale();
    Vec2F anchorSize = Vec2F(anchor->size()) * anchorScale;
    Vec2F adjacentSize = Vec2F(adjacent->size()) * adjacentScale;
    float width = anchorSize[0] + gap + adjacentSize[0];
    float height = std::max(anchorSize[1], adjacentSize[1]);
    float factor = 1.0f;
    if (width > 0.0f && height > 0.0f)
      factor = std::min({1.0f, (window[0] - 2.0f * margin) / width, (window[1] - 2.0f * margin) / height});
    factor = std::max(factor, MinMobileWindowScale / std::max(anchorScale, adjacentScale));
    if (factor < 1.0f) {
      anchorScale *= factor;
      adjacentScale *= factor;
      anchorSize *= factor;
      adjacentSize *= factor;
      width = anchorSize[0] + gap + adjacentSize[0];
      anchor->setRenderScale(anchorScale);
      adjacent->setRenderScale(adjacentScale);
      m_paneRenderCache.remove(anchor.get());
      m_paneRenderCache.remove(adjacent.get());
    }
    m_pairedPaneScale[anchor.get()] = anchorScale;
    m_pairedPaneScale[adjacent.get()] = adjacentScale;
    float left = std::max(0.0f, (window[0] - width) / 2.0f);
    Vec2F anchorPos(left, std::max(0.0f, (window[1] - anchorSize[1]) / 2.0f));
    Vec2F adjacentPos(left + anchorSize[0] + gap, std::max(0.0f, (window[1] - adjacentSize[1]) / 2.0f));
    anchor->setPosition(Vec2I::round(anchorPos / anchorScale));
    adjacent->setPosition(Vec2I::round(adjacentPos / adjacentScale));
    bringToTop(adjacent);
    return;
  }
#endif
  // Placement is done in screen interface units, so panes drawn at different
  // render scales (see fitPaneToWindow) still end up side by side.
  float anchorScale = anchor->renderScale();
  float adjacentScale = adjacent->renderScale();
  Vec2I window = windowSize();
  Vec2I anchorPos = Vec2I::round(Vec2F(anchor->position()) * anchorScale);
  Vec2I anchorSize = Vec2I::round(Vec2F(anchor->size()) * anchorScale);
  Vec2I adjacentSize = Vec2I::round(Vec2F(adjacent->size()) * adjacentScale);

  Vec2I centerAdjacent = anchorPos + (anchorSize / 2) - (adjacentSize / 2);
  centerAdjacent = centerAdjacent.piecewiseClamp(Vec2I(), (window - adjacentSize).piecewiseMax(Vec2I())); // keeps pane inside window

  Vec2I placed;
  if (anchorPos[0] + anchorSize[0] + gap + adjacentSize[0] <= window[0])
    placed = Vec2I(anchorPos[0] + anchorSize[0] + gap, centerAdjacent[1]); // place to the right
  else if (anchorPos[0] - gap - adjacentSize[0] >= 0)
    placed = Vec2I(anchorPos[0] - gap - adjacentSize[0], centerAdjacent[1]); // place to the left
  else if (anchorPos[1] + anchorSize[1] + gap + adjacentSize[1] <= window[1])
    placed = Vec2I(centerAdjacent[0], anchorPos[1] + anchorSize[1] + gap); // place above
  else if (anchorPos[1] - gap - adjacentSize[1] >= 0)
    placed = Vec2I(centerAdjacent[0], anchorPos[1] - gap - adjacentSize[1]); // place below
  else
    placed = centerAdjacent;
  adjacent->setPosition(adjacentScale == 1.0f ? placed : Vec2I::round(Vec2F(placed) / adjacentScale));

  bringToTop(adjacent);
}

void PaneManager::fitPaneToWindow(PanePtr const& pane) {
  // Called with no interface scale override active: windowSize() is the
  // whole screen in interface units.
  Vec2F window(windowSize());
  float oldScale = pane->renderScale();
  // A window asking for its own scale (the landscape inventory fills the
  // screen height) gets exactly what fits: aligning to whole pixels would
  // give up to 15% of it back.
  auto paired = m_pairedPaneScale.ptr(pane.get());
  bool custom = !paired && pane->mobilePreferredScale() > 0.0f;
  float preferred = custom ? pane->mobilePreferredScale() : MobileWindowPreferredScale;
  // Such a window keeps a margin to the screen edges and starts centered.
  Vec2F fitArea = custom ? window - Vec2F::filled(2.0f * std::max(8.0f, window.min() * MobileWindowMarginFraction)) : window;
  float newScale = mobileWindowFitScale(fitArea, Vec2F(pane->size()), m_context->interfaceScale(), preferred, !custom);
  if (paired && *paired > 0.0f)
    newScale = std::min(newScale, *paired);
  bool freeFloating = pane->anchor() == PaneAnchor::None;
  if (newScale != oldScale) {
    // Positions are in the pane's own (render-scaled) units; keep the pane's
    // on-screen center where it was.
    if (freeFloating && custom) {
      pane->setPosition(Vec2I::round((window / newScale - Vec2F(pane->size())) / 2));
    } else if (freeFloating) {
      Vec2F halfSize = Vec2F(pane->size()) / 2;
      Vec2F center = (Vec2F(pane->relativePosition()) + halfSize) * oldScale;
      pane->setPosition(Vec2I::round(center / newScale - halfSize));
    }
    pane->setRenderScale(newScale);
    m_paneRenderCache.remove(pane.get());
  }
  // Keep free-floating windows fully on screen (rotation, resolution changes,
  // dragging, or adjacent placement on a narrow phone).
  if (freeFloating) {
    Vec2I maxPosition = (Vec2I::floor(window / newScale) - pane->size()).piecewiseMax(Vec2I());
    Vec2I clamped = pane->relativePosition().piecewiseClamp(Vec2I(), maxPosition);
    if (clamped != pane->relativePosition())
      pane->setPosition(clamped);
  }
}

function<void()> PaneManager::applyPaneScale(PanePtr const& pane) const {
  float scale = pane->renderScale();
  if (scale == 1.0f)
    return {};
  m_context->setInterfaceScaleOverride(m_context->interfaceScale() * scale);
  return [context = m_context]() { context->setInterfaceScaleOverride({}); };
}

InputEvent PaneManager::paneEvent(PanePtr const& pane, InputEvent const& event) const {
  float scale = pane->renderScale();
  if (scale == 1.0f)
    return event;
  InputEvent scaled = event;
  if (auto e = scaled.ptr<MouseMoveEvent>())
    e->mousePosition /= scale;
  else if (auto e = scaled.ptr<MouseButtonDownEvent>())
    e->mousePosition /= scale;
  else if (auto e = scaled.ptr<MouseButtonUpEvent>())
    e->mousePosition /= scale;
  else if (auto e = scaled.ptr<MouseWheelEvent>())
    e->mousePosition /= scale;
  return scaled;
}

Vec2I PaneManager::panePosition(PanePtr const& pane, Vec2I const& position) const {
  float scale = pane->renderScale();
  if (scale == 1.0f)
    return position;
  return Vec2I::floor(Vec2F(position) / scale);
}

PanePtr PaneManager::getPaneAt(Set<PaneLayer> const& paneLayers, Vec2I const& position) const {
  for (auto const& layerPair : m_displayedPanes) {
    if (!paneLayers.contains(layerPair.first))
      continue;

    for (auto const& panePair : layerPair.second) {
      if (panePair.first->inWindow(panePosition(panePair.first, position)) && panePair.first->active())
        return panePair.first;
    }
  }

  return {};
}

PanePtr PaneManager::getPaneAt(Vec2I const& position) const {
  for (auto const& layerPair : m_displayedPanes) {
    for (auto const& panePair : layerPair.second) {
      if (panePair.first != m_activeTooltip
        && panePair.first->inWindow(panePosition(panePair.first, position))
        && panePair.first->active())
        return panePair.first;
    }
  }

  return {};
}

List<PanePtr> PaneManager::getAllPanes() {
  List<PanePtr> list;
  for (auto const& layerPair : m_displayedPanes) {
    for (auto const& panePair : layerPair.second) {
      if (panePair.first != m_activeTooltip && panePair.first->active())
        list.append(panePair.first);
    }
  }
  return list;
}

void PaneManager::setBackgroundWidget(WidgetPtr bg) {
  m_backgroundWidget = bg;
}

void PaneManager::dismissWhere(function<bool(PanePtr const&)> func) {
  if (!func)
    return;

  for (auto& layerPair : m_displayedPanes) {
    eraseWhere(layerPair.second, [&](auto& panePair) {
      if (func(panePair.first)) {
        panePair.first->dismissed();
        if (panePair.second)
          panePair.second(panePair.first);
        return true;
      }
      return false;
    });
  }
}

PanePtr PaneManager::keyboardCapturedPane() const {
  for (auto const& layerPair : m_displayedPanes) {
    for (auto const& panePair : layerPair.second) {
      if (panePair.first->keyboardCapturer())
        return panePair.first;
    }
  }

  return {};
}

WidgetPtr PaneManager::keyboardCapturedWidget() const {
  for (auto const& layerPair : m_displayedPanes) {
    for (auto const& panePair : layerPair.second) {
      if (auto capturer = panePair.first->keyboardCapturer())
        return capturer;
    }
  }

  return {};
}

bool PaneManager::keyboardCapturedForTextInput() const {
  if (auto widget = keyboardCapturedWidget())
    return widget->keyboardCaptureMode() == KeyboardCaptureMode::TextInput;
  return false;
}

void PaneManager::cursorHidden(InputEvent const& event) {
  if (auto pos = m_context->mousePosition(event))
    m_tooltipLastMousePos = *pos;
  m_cursorHidden = true;
  m_tooltipShowTimer.reset();
  if (m_activeTooltip) {
    dismiss(m_activeTooltip);
    m_activeTooltip.reset();
    m_tooltipParentPane.reset();
  }
}

bool PaneManager::sendInputEvent(InputEvent const& event) {
  if (auto navigation = event.ptr<UiNavigationEvent>())
    return handleUiNavigation(navigation->direction);

  if (!m_dispatchingTouch && !m_replayingSwipe && (event.is<MouseButtonDownEvent>() || event.is<MouseButtonUpEvent>() || event.is<MouseMoveEvent>())) {
    if (auto handled = handleTouchSwipe(event))
      return *handled;
  }

  if (!m_dispatchingTouch && (event.is<MouseButtonDownEvent>() || event.is<MouseButtonUpEvent>() || event.is<MouseMoveEvent>())) {
    bool pressFeedback = false;
    auto resolved = touchResolvedEvent(event, pressFeedback);
    m_dispatchingTouch = true;
    bool handled = sendInputEvent(resolved ? *resolved : event);
    m_dispatchingTouch = false;
    if (handled && pressFeedback)
      triggerTouchFeedback();
    return handled;
  }

  if (m_hasUiSelection && !m_sendingUiNavigationMouseButton && (event.is<MouseButtonDownEvent>() || event.is<MouseButtonUpEvent>())) {
    if (event.is<MouseButtonDownEvent>())
      clearUiNavigationTextInputFocus();
    m_sendingUiNavigationMouseButton = true;
    bool handled = sendInputEvent(uiNavigationMouseEvent(event));
    m_sendingUiNavigationMouseButton = false;
    clearInvalidUiSelection();
    return handled;
  }

  if (event.is<MouseMoveEvent>()) {
    if (!m_sendingUiNavigationMouseMove) {
      m_hasUiSelection = false;
      m_uiSelectionWidget = nullptr;
    }

    m_tooltipLastMousePos = *m_context->mousePosition(event);
    m_cursorHidden = false;

    for (auto const& layerPair : m_displayedPanes) {
      for (auto const& panePair : layerPair.second) {
        if (panePair.first->dragActive()) {
          // The drag origin was recorded in the pane's own units (paneEvent).
          panePair.first->drag(panePosition(panePair.first, *m_context->mousePosition(event)));
          return true;
        }
      }
    }
  }

  if (event.is<MouseButtonDownEvent>()) {
    m_tooltipShowTimer.reset();
    if (m_activeTooltip) {
      dismiss(m_activeTooltip);
      m_activeTooltip.reset();
      m_tooltipParentPane.reset();
      m_tooltipShowTimer.reset();
    }
  }

  if (event.is<MouseButtonUpEvent>()) {
    for (auto const& layerPair : m_displayedPanes) {
      for (auto const& panePair : layerPair.second) {
        if (panePair.first->dragActive()) {
          panePair.first->setDragActive(false, {});
          return true;
        }
      }
    }
  }

  // The gui close event can only be intercepted by a pane that has captured
  // the keyboard otherwise it will always be used to close first before being
  // a normal event. This is so a window can control its own closing if it
  // really needs to (like the keybindings window).
  if (event.is<KeyDownEvent>() && m_context->actions(event).contains(InterfaceAction::GuiClose)) {
    if (auto top = topPane({PaneLayer::ModalWindow, PaneLayer::Window})) {
      dismiss(top);
      return true;
    }
  }

  // If there is a pane that has captured the keyboard, keyboard events will
  // ONLY be sent to it.
  auto keyCapturePane = keyboardCapturedPane();
  if (keyCapturePane && (event.is<KeyDownEvent>() || event.is<KeyUpEvent>() || event.is<TextInputEvent>()))
    return keyCapturePane->sendEvent(event);

  bool foundModal = false;
  for (auto& layerPair : m_displayedPanes) {
    for (auto const& panePair : copy(layerPair.second)) {
      // Render-scaled panes see mouse coordinates in their own space. The
      // context scale is left alone, so anything they open (dialogs, menus)
      // is placed at the normal interface scale.
      bool consumed = panePair.first->sendEvent(paneEvent(panePair.first, event));
      if (consumed) {
        if (event.is<MouseButtonDownEvent>())
          layerPair.second.toFront(panePair.first);
        return true;
      }
      // If any modal windows are shown, Only the first modal window should
      // have a chance to consume the input event and all other panes below it
      // including different layers should ignore it.
      if (layerPair.first == PaneLayer::ModalWindow) {
        foundModal = true;
        break;
      }
    }
    if (foundModal)
      break;
  }

  return false;
}

void PaneManager::setForceReplay(bool forceReplay) {
  m_forceReplay = forceReplay;
}

uint64_t PaneManager::displayedPanesVersion() const {
  return m_displayedPanesVersion;
}

bool PaneManager::windowReplayActive() const {
  return m_windowReplay;
}

bool PaneManager::allDisplayedReplayable() const {
  for (auto const& layerPair : m_displayedPanes) {
    for (auto const& panePair : layerPair.second) {
      if (panePair.first->active() && !m_paneRenderCache.contains(panePair.first.get()))
        return false;
    }
  }
  return true;
}

void PaneManager::invalidatePane(Pane* pane) {
  m_paneRenderCache.remove(pane);
  ++m_displayedPanesVersion;
}

void PaneManager::render() {
  if (m_backgroundWidget) {
    auto size = m_backgroundWidget->size();
    m_backgroundWidget->setPosition(Vec2I((windowSize()[0] - size[0]) / 2, (windowSize()[1] - size[1]) / 2));
    m_backgroundWidget->render(RectI(Vec2I(), windowSize()));
  }

  // Self-measured frame pacing: only engage the pane replay cache when this
  // run is actually below ~20fps (same adaptive pattern as WorldClient's
  // entity render throttle). A machine with headroom renders every pane
  // fresh every frame, exactly as before.
  ++m_paneRenderFrame;
  int64_t nowUs = Time::monotonicMicroseconds();
  int64_t gapUs = m_lastRenderTimeUs != 0 ? nowUs - m_lastRenderTimeUs : 0;
  bool underLoad = gapUs > 50000;
  int64_t replayInterval = gapUs > 75000 ? 4 : 3;
  m_lastRenderTimeUs = nowUs;
  // Windows (inventory, crafting, containers) are immediate-mode widget trees
  // costing several milliseconds a frame each, so a phone that holds the
  // panel rate in the world can fall below it as soon as one opens. Once the
  // smoothed frame interval with a window open passes 18ms (~55fps), render
  // each pane fresh every other frame and replay that recording in between:
  // one frame (~17ms) of UI staleness, unnoticeable, for roughly half the
  // pane cost. Latched until every window closes, so the rate does not
  // oscillate as the replay engages and disengages.
  if (gapUs > 0 && gapUs < 250000)
    m_frameGapAvgUs += ((float)gapUs - m_frameGapAvgUs) / 16.0f;
  if (!topPane({PaneLayer::Window, PaneLayer::ModalWindow}))
    m_windowReplay = false;
#ifdef STAR_PLATFORM_MOBILE
  // Phones engage it as soon as a second window opens instead of waiting for
  // the rate to fall (which showed as a dip, and with several windows a
  // slide). A single window costs well under a millisecond now and some
  // animate every frame (the navigation console's orbits), so alone it
  // renders at the full rate unless the frame rate actually falls.
  else {
    size_t windows = 0;
    for (auto layer : {PaneLayer::Window, PaneLayer::ModalWindow})
      if (auto panes = m_displayedPanes.ptr(layer))
        windows += panes->size();
    if (windows >= 2 || m_frameGapAvgUs > 18000.0f)
      m_windowReplay = true;
  }
#else
  else if (m_frameGapAvgUs > 18000.0f)
    m_windowReplay = true;
#endif
  if (m_windowReplay && !underLoad) {
    underLoad = true;
    replayInterval = 2;
  }
  // Periodic sweep so recordings for dismissed panes don't accumulate. Never
  // on a force-replay frame: the caller was promised every displayed pane
  // can replay, and clearing here would force a fresh render mid-frame.
  if (m_paneRenderFrame % 300 == 0 && !m_forceReplay)
    m_paneRenderCache.clear();
  auto const& renderer = m_context->renderer();

#ifdef STAR_PLATFORM_MOBILE
  // Per-pane render cost ([perf-pm]): identifies which panes own the pane
  // layer's frame cost (fresh renders vs replays). Logged every ~150 frames.
  // All oSBM platforms (was Switch-only): the star-map/nav ScriptPane cost
  // investigation (issue #39) needs this in pulled iOS/Android/desktop logs.
  static int64_t s_pmFrames = 0, s_pmReplayUs = 0;
  static StringMap<int64_t> s_pmFreshUs;
  bool const perfRender = perfInstrumentation();
#endif
  // In window replay, panes alternate frames by their ordinal: with several
  // windows open, half of them render fresh on each frame instead of all of
  // them on the same frame (which made every other frame miss the vsync).
  size_t paneOrdinal = 0;
  for (auto const& layerPair : reverseIterate(m_displayedPanes)) {
    for (auto const& panePair : reverseIterate(layerPair.second)) {
      if (panePair.first->active()) {
        ++paneOrdinal;
        if (panePair.first == m_activeTooltip && !m_forceReplay) {
          auto layout = tooltipLayout(m_context->windowSize(), m_context->interfaceScale(),
              m_activeTooltip->size(), m_tooltipLastMousePos, m_tooltipMouseOffset);
          m_context->setInterfaceScaleOverride(layout.scale);
          auto restoreScale = finally([&] { m_context->setInterfaceScaleOverride({}); });
          m_activeTooltip->setPosition(layout.position);
          m_activeTooltip->setDrawingOffset({});
          // Position/size may change every frame. Record fresh tooltips so
          // Switch's forced replay can still reuse them during a sim tick.
          bool recording = renderer->beginPrimitiveRecording();
          m_activeTooltip->render(RectI({}, windowSize()));
          if (recording)
            m_paneRenderCache[m_activeTooltip.get()] = PaneRenderRecording{renderer->endPrimitiveRecording(), m_paneRenderFrame};
          continue;
        }
#ifdef STAR_PLATFORM_MOBILE
        // Shrink windows that would not fit on a phone screen. Skipped on
        // forced-replay frames, which must not touch live pane state.
        if (!m_forceReplay && (layerPair.first == PaneLayer::Window || layerPair.first == PaneLayer::ModalWindow))
          fitPaneToWindow(panePair.first);
#endif
        float baseInterfaceScale = m_context->interfaceScale();
        auto restorePaneScale = applyPaneScale(panePair.first);
        auto restoreGuard = finally([&] {
          if (restorePaneScale)
            restorePaneScale();
        });
        if (m_prevInterfaceScale != baseInterfaceScale)
          panePair.first->setPosition(
              calculateNewInterfacePosition(panePair.first, baseInterfaceScale / m_prevInterfaceScale));

        panePair.first->setDrawingOffset(calculatePaneOffset(panePair.first));
        bool replayed = false;
#ifdef STAR_PLATFORM_MOBILE
        int64_t paneStart = perfRender ? Time::monotonicMicroseconds() : 0;
#endif
        if (underLoad || m_forceReplay) {
          Pane* paneKey = panePair.first.get();
          if (auto cached = m_paneRenderCache.ptr(paneKey)) {
            bool freshTurn = m_windowReplay && replayInterval == 2
                && (uint64_t)(m_paneRenderFrame + paneOrdinal) % 2 == 0;
            bool moved = cached->origin != panePair.first->position() + panePair.first->drawingOffset();
            if (m_forceReplay || (m_paneRenderFrame - cached->frame < replayInterval && !freshTurn && !moved)) {
              renderer->playPrimitiveRecording(cached->segments);
              replayed = true;
            }
          }
          if (!replayed) {
            bool recording = renderer->beginPrimitiveRecording();
            panePair.first->render(RectI(Vec2I(), windowSize()));
            if (recording)
              m_paneRenderCache[paneKey] = PaneRenderRecording{renderer->endPrimitiveRecording(), m_paneRenderFrame,
                  panePair.first->position() + panePair.first->drawingOffset()};
          }
        } else {
          panePair.first->render(RectI(Vec2I(), windowSize()));
        }
#ifdef STAR_PLATFORM_MOBILE
        if (perfRender) {
          int64_t paneUs = Time::monotonicMicroseconds() - paneStart;
          if (replayed)
            s_pmReplayUs += paneUs;
          else
            s_pmFreshUs[panePair.first->title().empty() ? String(typeid(*panePair.first).name()) : panePair.first->title()] += paneUs;
        }
#endif
      }
    }
  }
#ifdef STAR_PLATFORM_MOBILE
  if (perfRender && ++s_pmFrames >= 150) {
    String breakdown;
    for (auto const& p : s_pmFreshUs)
      breakdown += strf(" {}={}us", p.first, p.second / s_pmFrames);
    Logger::info("[perf-pm] replay={:.1f}ms fresh:{}", s_pmReplayUs / 1e3 / s_pmFrames, breakdown);
    s_pmFrames = 0;
    s_pmReplayUs = 0;
    s_pmFreshUs.clear();
  }
#endif

  m_context->resetInterfaceScissorRect();
  drawUiSelection();
  m_prevInterfaceScale = m_context->interfaceScale();
}

void PaneManager::update(float dt) {
  // A finger resting in a scroll area without moving is a press, not a
  // swipe: hand it over so holding and dragging (an item, say) still work.
  if (m_touchSwipe && !m_touchSwipe->scrolling && !m_touchSwipe->released
      && Time::monotonicTime() - m_touchSwipe->startTime > TouchSwipeHoldTime)
    replaySwipePress();

  if (m_flingArea) {
    Vec2I max = m_flingArea->maxScrollPosition();
    m_flingOffset += m_flingVelocity * dt;
    m_flingVelocity *= std::exp(-dt * 3.5f);
    Vec2F clamped = m_flingOffset.piecewiseClamp(Vec2F(), Vec2F(max));
    m_flingArea->scrollAreaBy(Vec2I::round(clamped) - m_flingArea->scrollOffset());
    if (clamped != m_flingOffset || vmag(m_flingVelocity) < 15.0f || !m_flingArea->active())
      m_flingArea.reset();
    m_flingOffset = clamped;
  }

  auto newTooltipParentPane = getPaneAt(m_tooltipLastMousePos);

  bool updateTooltip = m_tooltipShowTimer.tick(dt) || (m_activeTooltip && (
    vmag(m_tooltipInitialPosition - m_tooltipLastMousePos) > m_tooltipMouseoverRadius
    || m_tooltipParentPane != newTooltipParentPane
    || !m_tooltipParentPane->inWindow(panePosition(m_tooltipParentPane, m_tooltipLastMousePos))));

  if (updateTooltip) {
    if (m_activeTooltip) {
      dismiss(m_activeTooltip);
      m_activeTooltip.reset();
      m_tooltipParentPane.reset();
    }

    m_tooltipShowTimer.reset();
    if (newTooltipParentPane && !m_cursorHidden) {
      if (auto tooltip = newTooltipParentPane->createTooltip(panePosition(newTooltipParentPane, m_tooltipLastMousePos))) {
        m_activeTooltip = std::move(tooltip);
        m_tooltipParentPane = std::move(newTooltipParentPane);
        m_tooltipInitialPosition = m_tooltipLastMousePos;
        displayPane(PaneLayer::Tooltip, m_activeTooltip);
      }
    }
  }

  for (auto const& layerPair : m_displayedPanes) {
    for (auto const& panePair : copy(layerPair.second)) {
      if (panePair.first->isDismissed())
        dismiss(panePair.first);
    }
  }

  // Under-load pane UPDATE throttle, companion to the render replay cache:
  // pane update() calls (widget-tree state refresh -- e.g. TeamBar rebuilds
  // its member list every call) cost ~4ms/frame. When this run is measurably
  // struggling (same 50ms heuristic as everywhere else) run them every 2nd
  // call, passing the ACCUMULATED dt so GameTimers and animations inside
  // panes stay wall-clock correct, just at half refresh granularity. tick()
  // (dismissal bookkeeping) stays per-frame -- it's cheap and dismissal
  // latency is user-visible.
  {
    int64_t nowUs = Time::monotonicMicroseconds();
    bool updateUnderLoad = m_lastUpdateTimeUs != 0 && (nowUs - m_lastUpdateTimeUs) > 50000;
    m_lastUpdateTimeUs = nowUs;
    m_pendingUpdateDt += dt;
    bool runUpdates = !updateUnderLoad || (++m_updateCounter % 2 == 0);
#ifdef STAR_PLATFORM_MOBILE
    // Per-pane update() cost ([perf-pmu]), the update-side companion of
    // [perf-pm]: for the nav/star-map ScriptPane the Lua update rebuilds the
    // whole canvas, so this line is where that cost shows up.
    static int64_t s_pmuFrames = 0;
    static StringMap<int64_t> s_pmuUs;
    bool const perfUpdate = perfInstrumentation();
#endif
    for (auto const& layerPair : reverseIterate(m_displayedPanes)) {
      for (auto const& panePair : reverseIterate(layerPair.second)) {
        panePair.first->tick(dt);
        if (runUpdates && panePair.first->active()) {
#ifdef STAR_PLATFORM_MOBILE
          if (perfUpdate) {
            int64_t updStart = Time::monotonicMicroseconds();
            panePair.first->update(m_pendingUpdateDt);
            s_pmuUs[panePair.first->title().empty() ? String(typeid(*panePair.first).name()) : panePair.first->title()] +=
                Time::monotonicMicroseconds() - updStart;
          } else {
            panePair.first->update(m_pendingUpdateDt);
          }
#else
          panePair.first->update(m_pendingUpdateDt);
#endif
        }
      }
    }
    if (runUpdates)
      m_pendingUpdateDt = 0.0f;
#ifdef STAR_PLATFORM_MOBILE
    if (perfUpdate && ++s_pmuFrames >= 150) {
      if (!s_pmuUs.empty()) {
        String breakdown;
        for (auto const& p : s_pmuUs)
          breakdown += strf(" {}={}us", p.first, p.second / s_pmuFrames);
        Logger::info("[perf-pmu] update:{}", breakdown);
      }
      s_pmuFrames = 0;
      s_pmuUs.clear();
    }
#endif
  }

  clearInvalidUiSelection();
}

bool PaneManager::handleUiNavigation(UiNavigationDirection direction) {
  clearUiNavigationTextInputFocus();

  List<UiNavigationCandidate> candidates;
  bool foundModal = false;
  for (auto const& layerPair : m_displayedPanes) {
    for (auto const& panePair : layerPair.second) {
      if (panePair.first == m_activeTooltip || !panePair.first->active())
        continue;

      collectUiNavigationCandidates(panePair.first.get(), candidates, false, {}, panePair.first->renderScale());

      if (layerPair.first == PaneLayer::ModalWindow) {
        foundModal = true;
        break;
      }
    }
    if (foundModal)
      break;
  }

  auto selected = chooseUiNavigationCandidate(candidates, direction);
  if (!selected)
    return false;

  m_hasUiSelection = true;
  m_uiSelectionWidget = selected->widget;
  m_uiSelectionRect = selected->rect;

  Vec2F mousePosition = Vec2F(selected->center) * m_context->interfaceScale();
  MouseMoveEvent moveEvent{{0.0f, 0.0f}, mousePosition, true};
  m_sendingUiNavigationMouseMove = true;
  sendInputEvent(moveEvent);
  m_sendingUiNavigationMouseMove = false;
  return true;
}

void PaneManager::collectUiNavigationCandidates(Widget* widget, List<UiNavigationCandidate>& candidates, bool includeSelf, Maybe<RectI> selectableAncestorRect, float scale) const {
  if (!widget || !widget->active())
    return;

  bool selectableSelf = includeSelf && uiNavigationCandidateWidget(widget);

  if (selectableSelf) {
    RectI rect = widget->screenBoundRect();
    // Render-scaled panes lay out in their own units; selection works in
    // plain interface units.
    if (scale != 1.0f)
      rect = RectI::integral(RectF(rect).scaled(scale));
    if (!rect.isEmpty() && rect.size()[0] >= 3 && rect.size()[1] >= 3) {
      RectI visibleRect = rect.limited(RectI::withSize(Vec2I(), windowSize()));
      if (!visibleRect.isEmpty()) {
        candidates.append({widget, visibleRect, visibleRect.center(), selectableAncestorRect});
        selectableAncestorRect = visibleRect;
      }
    }
  }

  for (size_t i = 0; i < widget->numChildren(); ++i)
    collectUiNavigationCandidates(widget->getChildNum(i).get(), candidates, true, selectableAncestorRect, scale);
}

bool PaneManager::uiNavigationCandidateWidget(Widget* widget) const {
  if (!widget->interactive() || widget->mouseTransparent())
    return false;
  // Layout containers and decorative HUD widgets inherit interactive() from
  // Widget, but have no action for controller activation. Still visit their
  // children so buttons inside a layout remain reachable.
  if (typeid(*widget) == typeid(Widget) || is<LabelWidget>(widget) || is<ImageWidget>(widget) || is<PortraitWidget>(widget)
      || is<ImageStretchWidget>(widget) || is<ProgressWidget>(widget) || is<FuelWidget>(widget))
    return false;
  return true;
}

Maybe<PaneManager::UiNavigationCandidate> PaneManager::chooseUiNavigationCandidate(List<UiNavigationCandidate> const& candidates, UiNavigationDirection direction) const {
  if (candidates.empty())
    return {};

  Vec2I origin = m_hasUiSelection ? m_uiSelectionRect.center() : uiNavigationOrigin(direction);
  Maybe<UiNavigationCandidate> best;
  float bestScore = std::numeric_limits<float>::max();

  for (auto const& candidate : candidates) {
    Vec2I delta = candidate.center - origin;
    float primary;
    float perpendicular;
    switch (direction) {
      case UiNavigationDirection::Up:
        primary = delta[1];
        perpendicular = std::abs(delta[0]);
        break;
      case UiNavigationDirection::Down:
        primary = -delta[1];
        perpendicular = std::abs(delta[0]);
        break;
      case UiNavigationDirection::Left:
        primary = -delta[0];
        perpendicular = std::abs(delta[1]);
        break;
      case UiNavigationDirection::Right:
      default:
        primary = delta[0];
        perpendicular = std::abs(delta[1]);
        break;
    }

    if (primary <= 0.0f)
      continue;

    float score = primary + perpendicular * 2.0f;
    if (candidate.selectableAncestorRect && (!m_hasUiSelection || *candidate.selectableAncestorRect != m_uiSelectionRect))
      score += 100000.0f;

    if (score < bestScore) {
      bestScore = score;
      best = candidate;
    }
  }

  return best;
}

Vec2I PaneManager::uiNavigationOrigin(UiNavigationDirection direction) const {
  Vec2I size = windowSize();
  switch (direction) {
    case UiNavigationDirection::Up:
      return {size[0] / 2, 0};
    case UiNavigationDirection::Down:
      return {size[0] / 2, size[1]};
    case UiNavigationDirection::Left:
      return {size[0], size[1] / 2};
    case UiNavigationDirection::Right:
    default:
      return {0, size[1] / 2};
  }
}

Vec2I PaneManager::uiNavigationSelectedCenter() const {
  return m_uiSelectionRect.center();
}

InputEvent PaneManager::uiNavigationMouseEvent(InputEvent const& event) const {
  Vec2F mousePosition = Vec2F(uiNavigationSelectedCenter()) * m_context->interfaceScale();
  if (auto down = event.ptr<MouseButtonDownEvent>())
    return MouseButtonDownEvent{down->mouseButton, mousePosition, down->fromTouch};
  if (auto up = event.ptr<MouseButtonUpEvent>())
    return MouseButtonUpEvent{up->mouseButton, mousePosition, up->fromTouch};
  return event;
}

void PaneManager::clearUiNavigationTextInputFocus() {
  if (auto widget = keyboardCapturedWidget()) {
    if (widget->keyboardCaptureMode() == KeyboardCaptureMode::TextInput)
      widget->blur();
  }
}

void PaneManager::clearInvalidUiSelection() {
  if (!m_hasUiSelection)
    return;

  List<UiNavigationCandidate> candidates;
  bool foundModal = false;
  for (auto const& layerPair : m_displayedPanes) {
    for (auto const& panePair : layerPair.second) {
      if (panePair.first == m_activeTooltip || panePair.first->isDismissed() || !panePair.first->active())
        continue;

      collectUiNavigationCandidates(panePair.first.get(), candidates, false, {}, panePair.first->renderScale());

      if (layerPair.first == PaneLayer::ModalWindow) {
        foundModal = true;
        break;
      }
    }
    if (foundModal)
      break;
  }

  for (auto const& candidate : candidates) {
    if (candidate.widget == m_uiSelectionWidget) {
      m_uiSelectionRect = candidate.rect;
      return;
    }
  }

  m_hasUiSelection = false;
  m_uiSelectionWidget = nullptr;
}

void PaneManager::drawUiSelection() const {
  if (!m_hasUiSelection)
    return;

  RectI rect = m_uiSelectionRect.padded(3);
  m_context->drawInterfaceQuad(RectF(rect), Vec4B(80, 180, 255, 36));
  m_context->drawInterfacePolyLines(PolyF(rect), Vec4B(120, 220, 255, 230), 2.0f);
}

namespace {

// Distance from a point to the nearest point of a rect; 0 inside it.
float distanceToRect(RectI const& rect, Vec2I const& point) {
  float dx = std::max({rect.xMin() - point[0], point[0] - (rect.xMax() - 1), 0});
  float dy = std::max({rect.yMin() - point[1], point[1] - (rect.yMax() - 1), 0});
  return std::sqrt(dx * dx + dy * dy);
}

// The point inside `rect` nearest to `point`, kept one unit off the edges so
// rounding cannot push it back outside. Keeping the finger's position (rather
// than the rect's centre) matters for grids: a touch just below an inventory
// lands in the nearest slot, not the middle one.
// Controls the finger drags rather than taps: a slider's jog and a scroll
// bar's thumb. Clamping their presses or moves would pin them in place.
bool touchDragWidget(Widget const* widget) {
  if (is<ScrollThumb>(widget))
    return true;
  if (is<ButtonWidget>(widget)) {
    if (auto parent = widget->parent())
      return is<SliderBarWidget>(parent);
  }
  return false;
}

Vec2I clampIntoRect(RectI const& rect, Vec2I const& point) {
  int xLow = rect.xMin() + 1, xHigh = std::max(xLow, rect.xMax() - 2);
  int yLow = rect.yMin() + 1, yHigh = std::max(yLow, rect.yMax() - 2);
  return {std::clamp(point[0], xLow, xHigh), std::clamp(point[1], yLow, yHigh)};
}

}

namespace {

// The innermost scroll area under `position` that has something to scroll,
// or none if the finger is on a scroll bar (those keep their own dragging).
ScrollAreaPtr scrollAreaAt(WidgetPtr const& root, Vec2I const& position) {
  ScrollAreaPtr found;
  WidgetPtr current = root;
  while (current) {
    if (is<ScrollBar>(current) || is<ScrollThumb>(current))
      return {};
    if (auto area = as<ScrollArea>(current)) {
      Vec2I max = area->maxScrollPosition();
      if ((area->verticalScroll() && max[1] > 0) || (area->horizontalScroll() && max[0] > 0))
        found = area;
    }
    WidgetPtr next;
    for (size_t i = current->numChildren(); i-- > 0;) {
      auto child = current->getChildNum(i);
      if (child && child->active() && child->inMember(position)) {
        next = child;
        break;
      }
    }
    current = next;
  }
  return found;
}

}

Maybe<bool> PaneManager::handleTouchSwipe(InputEvent const& event) {
  if (auto down = event.ptr<MouseButtonDownEvent>()) {
    m_touchSwipe.reset();
    if (!down->fromTouch || down->mouseButton != MouseButton::Left)
      return {};
    // A new touch stops a list that is still coasting.
    m_flingArea.reset();

    Vec2I position = *m_context->mousePosition(event);
    auto pane = getPaneAt(position);
    if (!pane)
      return {};
    // Under a modal window, only the modal window takes touches.
    if (auto modal = m_displayedPanes.ptr(PaneLayer::ModalWindow)) {
      if (!modal->empty() && !modal->contains(pane))
        return {};
    }
    auto area = scrollAreaAt(pane, panePosition(pane, position));
    if (!area)
      return {};

    TouchSwipe swipe;
    swipe.pane = pane;
    swipe.area = area;
    swipe.down = event;
    swipe.start = position;
    swipe.startOffset = area->scrollOffset();
    swipe.startTime = swipe.lastTime = Time::monotonicTime();
    swipe.lastPosition = position;
    m_touchSwipe = swipe;
    return true;
  }

  if (!m_touchSwipe)
    return {};
  auto& swipe = *m_touchSwipe;

  if (swipe.released) {
    if (event.is<MouseButtonUpEvent>())
      m_touchSwipe.reset();
    return {};
  }

  if (event.is<MouseMoveEvent>()) {
    Vec2I position = *m_context->mousePosition(event);
    Vec2I panePos = panePosition(swipe.pane, position);
    Vec2I delta = panePos - panePosition(swipe.pane, swipe.start);
    if (!swipe.scrolling && vmag(Vec2F(delta)) >= TouchSwipeThreshold)
      swipe.scrolling = true;

    if (swipe.scrolling) {
      // The content follows the finger: offsets count up from the bottom (and
      // from the left), so moving the finger up shows what is below.
      Vec2I target = swipe.startOffset - delta;
      if (!swipe.area->horizontalScroll())
        target[0] = swipe.startOffset[0];
      if (!swipe.area->verticalScroll())
        target[1] = swipe.startOffset[1];
      target = target.piecewiseClamp(Vec2I(), swipe.area->maxScrollPosition());
      swipe.area->scrollAreaBy(target - swipe.area->scrollOffset());

      double now = Time::monotonicTime();
      double elapsed = now - swipe.lastTime;
      if (elapsed > 0.0) {
        Vec2F sample = Vec2F(panePos - panePosition(swipe.pane, swipe.lastPosition)) / (float)elapsed;
        if (!swipe.area->horizontalScroll())
          sample[0] = 0.0f;
        if (!swipe.area->verticalScroll())
          sample[1] = 0.0f;
        float blend = (float)std::min(1.0, elapsed / 0.05);
        swipe.velocity = swipe.velocity * (1.0f - blend) + sample * blend;
      }
      swipe.lastPosition = position;
      swipe.lastTime = now;
    }
    return true;
  }

  if (event.is<MouseButtonUpEvent>()) {
    if (swipe.scrolling) {
      // Lifting the finger mid-motion lets the content coast; lifting it
      // after a pause stops it where it is.
      if (Time::monotonicTime() - swipe.lastTime < 0.1 && vmag(swipe.velocity) > 60.0f) {
        m_flingArea = swipe.area;
        m_flingVelocity = -swipe.velocity;
        m_flingOffset = Vec2F(swipe.area->scrollOffset());
      }
      m_touchSwipe.reset();
      return true;
    }

    // A tap: the held press, then this release.
    replaySwipePress();
    m_touchSwipe.reset();
    m_replayingSwipe = true;
    bool handled = sendInputEvent(event);
    m_replayingSwipe = false;
    return handled;
  }

  return {};
}

void PaneManager::replaySwipePress() {
  if (!m_touchSwipe || m_touchSwipe->released)
    return;
  m_touchSwipe->released = true;
  InputEvent down = m_touchSwipe->down;
  m_replayingSwipe = true;
  sendInputEvent(down);
  m_replayingSwipe = false;
}

float PaneManager::touchRadiusInterface() const {
  float radius = touchTargetRadius();
  float scale = m_context->interfaceScale();
  if (!(radius > 0.0f) || !(scale > 0.0f))
    return 0.0f;
  return radius / scale;
}

InputEvent PaneManager::withInterfacePosition(InputEvent const& event, Vec2I const& position) const {
  // GuiContext::mousePosition truncates pixels / scale, so aim at the middle
  // of the interface unit.
  Vec2F pixels = (Vec2F(position) + Vec2F(0.5f, 0.5f)) * m_context->interfaceScale();
  InputEvent moved = event;
  if (auto e = moved.ptr<MouseMoveEvent>())
    e->mousePosition = pixels;
  else if (auto e = moved.ptr<MouseButtonDownEvent>())
    e->mousePosition = pixels;
  else if (auto e = moved.ptr<MouseButtonUpEvent>())
    e->mousePosition = pixels;
  return moved;
}

Maybe<PaneManager::TouchTarget> PaneManager::findTouchTarget(Vec2I const& position, float radius, bool& exactHit) const {
  exactHit = false;

  // A touch inside a window only considers that window's controls, so a
  // button of a window underneath can never steal it. A touch outside every
  // window (just past a corner close button, for instance) considers all.
  PanePtr hitPane = getPaneAt(position);

  List<UiNavigationCandidate> candidates;
  bool foundModal = false;
  for (auto const& layerPair : m_displayedPanes) {
    for (auto const& panePair : layerPair.second) {
      auto const& pane = panePair.first;
      if (pane == m_activeTooltip || pane->isDismissed() || !pane->active())
        continue;
      if (!hitPane || pane == hitPane)
        collectUiNavigationCandidates(pane.get(), candidates, false, {}, pane->renderScale());
      if (layerPair.first == PaneLayer::ModalWindow) {
        foundModal = true;
        break;
      }
    }
    if (foundModal)
      break;
  }

  Maybe<TouchTarget> best;
  float bestScore = std::numeric_limits<float>::max();
  for (auto const& candidate : candidates) {
    auto button = dynamic_cast<ButtonWidget const*>(candidate.widget);
    bool disabled = button && button->isDisabled();
    bool dragWidget = touchDragWidget(candidate.widget);

    float distance = distanceToRect(candidate.rect, position);
    if (distance <= 0.0f) {
      // Landed on a control: no resolving needed. Later candidates are deeper
      // or drawn above earlier ones, so the last hit is the one under the
      // finger. A disabled button or a dragged control still counts as a hit
      // (a tap on a greyed-out button must not press its neighbour) but gets
      // no target: nothing to hold the press on.
      exactHit = true;
      if (disabled || dragWidget)
        best.reset();
      else
        best = TouchTarget{candidate.widget, candidate.rect, button != nullptr};
      continue;
    }
    if (exactHit || disabled || dragWidget || distance > radius)
      continue;

    // Nearest control wins. Buttons are favoured slightly over other
    // controls at a similar distance, then smaller controls over larger
    // ones, so a close button beside a list still gets the tap.
    float area = (float)candidate.rect.width() * (float)candidate.rect.height();
    float score = distance - (button ? 1.5f : 0.0f) + std::min(area, 10000.0f) * 1e-4f;
    if (score < bestScore) {
      bestScore = score;
      best = TouchTarget{candidate.widget, candidate.rect, button != nullptr};
    }
  }

  return best;
}

Maybe<InputEvent> PaneManager::touchResolvedEvent(InputEvent const& event, bool& pressFeedback) {
  pressFeedback = false;

  if (auto down = event.ptr<MouseButtonDownEvent>()) {
    m_touchTarget.reset();
    if (!down->fromTouch || down->mouseButton != MouseButton::Left)
      return {};
    float radius = touchRadiusInterface();
    if (radius <= 0.0f)
      return {};

    Vec2I position = *m_context->mousePosition(event);
    bool exactHit = false;
    auto target = findTouchTarget(position, radius, exactHit);
    if (!target)
      return {};

    pressFeedback = target->button;
    if (target->button)
      m_touchTarget = target;
    if (exactHit)
      return {};
    return withInterfacePosition(event, clampIntoRect(target->rect, position));
  }

  if (!m_touchTarget)
    return {};

  // While a touched button is held, moves and the release that stay within
  // reach of it are kept on it; leaving that reach cancels the press as usual.
  bool release = event.is<MouseButtonUpEvent>();
  if (release && !event.get<MouseButtonUpEvent>().fromTouch) {
    m_touchTarget.reset();
    return {};
  }

  Vec2I position = *m_context->mousePosition(event);
  RectI rect = m_touchTarget->rect;
  int reach = (int)std::ceil(touchRadiusInterface());

  Maybe<InputEvent> result;
  if (rect.contains(position)) {
    // On the button already.
  } else if (reach > 0 && rect.padded(reach).contains(position)) {
    result = withInterfacePosition(event, clampIntoRect(rect, position));
  } else {
    m_touchTarget.reset();
  }

  if (release)
    m_touchTarget.reset();
  return result;
}

List<RectF> PaneManager::windowScreenRects() const {
  List<RectF> rects;
  float interfaceScale = m_context->interfaceScale();
  // Tooltips too (an item's details from a long press on the hotbar), so
  // they are not drawn under the touch controls either.
  for (auto layer : {PaneLayer::Window, PaneLayer::ModalWindow, PaneLayer::Tooltip}) {
    if (auto panes = m_displayedPanes.ptr(layer)) {
      for (auto const& pair : *panes) {
        if (pair.first->active())
          rects.append(RectF(pair.first->screenBoundRect()).scaled(pair.first->renderScale() * interfaceScale));
      }
    }
  }
  return rects;
}

Vec2I PaneManager::windowSize() const {
  return Vec2I(m_context->windowInterfaceSize());
}

Vec2I PaneManager::calculatePaneOffset(PanePtr const& pane) const {
  Vec2I size = pane->size();
  switch (pane->anchor()) {
    case PaneAnchor::None:
      return pane->anchorOffset();
    case PaneAnchor::BottomLeft:
      return pane->anchorOffset();
    case PaneAnchor::BottomRight:
      return pane->anchorOffset() + Vec2I{windowSize()[0] - size[0], 0};
    case PaneAnchor::TopLeft:
      return pane->anchorOffset() + Vec2I{0, windowSize()[1] - size[1]};
    case PaneAnchor::TopRight:
      return pane->anchorOffset() + (windowSize() - size);
    case PaneAnchor::CenterTop:
      return pane->anchorOffset() + Vec2I{(windowSize()[0] - size[0]) / 2, windowSize()[1] - size[1]};
    case PaneAnchor::CenterBottom:
      return pane->anchorOffset() + Vec2I{(windowSize()[0] - size[0]) / 2, 0};
    case PaneAnchor::CenterLeft:
      return pane->anchorOffset() + Vec2I{0, (windowSize()[1] - size[1]) / 2};
    case PaneAnchor::CenterRight:
      return pane->anchorOffset() + Vec2I{windowSize()[0] - size[0], (windowSize()[1] - size[1]) / 2};
    case PaneAnchor::Center:
      return pane->anchorOffset() + ((windowSize() - size) / 2);
    default:
      return pane->anchorOffset();
  }
}

Vec2I PaneManager::calculateNewInterfacePosition(PanePtr const& pane, float interfaceScaleRatio) const {
  Vec2F position(pane->relativePosition());
  Vec2F size(pane->size());
  Mat3F scale;
  switch (pane->anchor()) {
    case PaneAnchor::None:
      scale = Mat3F::scaling(interfaceScaleRatio, Vec2F(windowSize()) / 2);
      break;
    case PaneAnchor::BottomLeft:
      scale = Mat3F::scaling(interfaceScaleRatio);
      break;
    case PaneAnchor::BottomRight:
      scale = Mat3F::scaling(interfaceScaleRatio, {size[0], 0});
      break;
    case PaneAnchor::TopLeft:
      scale = Mat3F::scaling(interfaceScaleRatio, {0, size[1]});
      break;
    case PaneAnchor::TopRight:
      scale = Mat3F::scaling(interfaceScaleRatio, size);
      break;
    case PaneAnchor::CenterTop:
      scale = Mat3F::scaling(interfaceScaleRatio, {size[0] / 2, size[1]});
      break;
    case PaneAnchor::CenterBottom:
      scale = Mat3F::scaling(interfaceScaleRatio, {size[0] / 2, 0});
      break;
    case PaneAnchor::CenterLeft:
      scale = Mat3F::scaling(interfaceScaleRatio, {0, size[1] / 2});
      break;
    case PaneAnchor::CenterRight:
      scale = Mat3F::scaling(interfaceScaleRatio, {size[0], size[1] / 2});
      break;
    case PaneAnchor::Center:
      scale = Mat3F::scaling(interfaceScaleRatio, size / 2);
      break;
    default:
      scale = Mat3F::scaling(interfaceScaleRatio, Vec2F(windowSize()) / 2);
  }
  return Vec2I::round((scale * Vec3F(position, 0)).vec2());
}

bool PaneManager::dismiss(PanePtr const& pane) {
  bool dismissed = false;
  for (auto& layerPair : m_displayedPanes) {
    if (auto panePair = layerPair.second.maybeTake(pane)) {
      dismissed = true;
      // The other window of a side-by-side pair goes back to its own size.
      if (m_pairedPaneScale.contains(pane.get()))
        m_pairedPaneScale.clear();
      ++m_displayedPanesVersion;
      panePair->first->dismissed();
      if (panePair->second)
        panePair->second(pane);
    }
  }

  return dismissed;
}

}
