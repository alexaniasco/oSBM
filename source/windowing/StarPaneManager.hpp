#pragma once

#include "StarPane.hpp"
#include "StarOrderedMap.hpp"
#include "StarBiMap.hpp"
#include "StarGameTimers.hpp"
#include "StarRenderer.hpp"

namespace Star {

STAR_CLASS(PaneManager);
class ScrollArea;
typedef shared_ptr<ScrollArea> ScrollAreaPtr;

enum class PaneLayer {
  // A special class of window only meant to be used by PaneManager to display
  // tooltips given by Pane::createTooltip
  Tooltip,
  // A special class of window that is displayed above all other windows and
  // turns off input to other windows and the hud until it is dismissed.
  ModalWindow,
  // Window layer for regular windows that are regularly displayed and
  // dismissed and dragged around.
  Window,
  // The bottom GUI layer, for persistent hud elements that are always or almost
  // always shown.  Not key dismissable.
  Hud,
  // Layer for interface elements which are logically part of the world but
  // handled by GUI panes (such as wires)
  World
};
extern EnumMap<PaneLayer> const PaneLayerNames;


// This class handles a set of panes to be drawn as a collective windowing
// interface.  It is a set of panes on separate distinct layers, where each
// layer contains a z-ordered list of panes to display.
class PaneManager {
public:
  typedef function<void(PanePtr const&)> DismissCallback;

  PaneManager();

  // Display a pane on any given layer.  The pane lifetime in this class is
  // only during display, once dismissed, the pane is forgotten completely.
  void displayPane(PaneLayer paneLayer, PanePtr const& pane, DismissCallback onDismiss = {});

  bool isDisplayed(PanePtr const& pane) const;

  // Dismiss a given displayed pane.  Pane must already be displayed.
  void dismissPane(PanePtr const& pane);

  // Dismisses all panes in the given layers.
  void dismissAllPanes(Set<PaneLayer> const& paneLayers);
  void dismissAllPanes();

  PanePtr topPane(Set<PaneLayer> const& paneLayers) const;
  PanePtr topPane() const;

  // Brign an already displayed pane to the top of its layer.
  void bringToTop(PanePtr const& pane);

  // Position a pane adjacent to an anchor pane in a direction where
  // it will fit on the screen
  void bringPaneAdjacent(PanePtr const& anchor, PanePtr const& adjacent, int gap);

  PanePtr getPaneAt(Set<PaneLayer> const& paneLayers, Vec2I const& position) const;
  PanePtr getPaneAt(Vec2I const& position) const;
  List<PanePtr> getAllPanes();

  void setBackgroundWidget(WidgetPtr bg);

  void dismissWhere(function<bool(PanePtr const&)> func);

  // Returns the pane/widget that has captured the keyboard, if any.
  PanePtr keyboardCapturedPane() const;
  WidgetPtr keyboardCapturedWidget() const;
  // Returns true if the current widget that has captured the keyboard is
  // accepting text input.
  bool keyboardCapturedForTextInput() const;

  bool sendInputEvent(InputEvent const& event);
  // The cursor was hidden away (a touch ended): close any tooltip and stop
  // timing the hover, so nothing pops up where the finger was.
  void cursorHidden(InputEvent const& event);

  // Invalidate retained UI after a pane rebuilds its widget geometry.
  void invalidatePane(Pane* pane);

  void render();
  void update(float dt);

  // Sim-overlap support (Switch): when force-replay is set, render() replays
  // every displayed pane's recorded primitives regardless of age -- no fresh
  // pane renders, so no pane reads live game state and the frame's UI phase
  // can safely overlap the concurrently-running sim tick.
  // allDisplayedReplayable() reports whether every active displayed pane has
  // a recording to replay (a pane opened this frame does not).
  void setForceReplay(bool forceReplay);
  bool allDisplayedReplayable() const;
  // Incremented whenever a pane is displayed or dismissed; lets the retained
  // HUD overlay detect that its captured frame no longer matches the pane set.
  uint64_t displayedPanesVersion() const;
  // True while a window is open on a device that could not hold ~55fps with
  // it (see render()): the HUD bars use the same alternate-frame replay.
  bool windowReplayActive() const;
  // Screen rectangles (pixels, y up) of the open windows, so on-screen
  // touch controls under them can step aside.
  List<RectF> windowScreenRects() const;

private:
  struct UiNavigationCandidate {
    Widget const* widget;
    RectI rect;
    Vec2I center;
    Maybe<RectI> selectableAncestorRect;
  };

  // A control a touch was resolved to: its rect in interface units, and
  // whether it is a button (buttons keep their press while the finger stays
  // within reach, so a slightly shaky tap still activates them).
  struct TouchTarget {
    Widget const* widget;
    RectI rect;
    bool button;
  };

  // Touch assistance: a finger that lands near, but not on, a control is
  // treated as landing on it. Returns the event to dispatch in place of
  // `event`, if it changes; `pressFeedback` is set when a touch presses a
  // button, for haptic feedback.
  Maybe<InputEvent> touchResolvedEvent(InputEvent const& event, bool& pressFeedback);
  Maybe<TouchTarget> findTouchTarget(Vec2I const& position, float radius, bool& exactHit) const;
  float touchRadiusInterface() const;
  InputEvent withInterfacePosition(InputEvent const& event, Vec2I const& position) const;

  Vec2I windowSize() const;
  Vec2I calculatePaneOffset(PanePtr const& pane) const;
  // Applies a pane's render scale to the GUI context for the guard's
  // lifetime (positioning, rendering and input all read the context scale).
  function<void()> applyPaneScale(PanePtr const& pane) const;
  // Interface position (at the unscaled interface scale) in pane units.
  Vec2I panePosition(PanePtr const& pane, Vec2I const& position) const;
  // Mouse events with positions mapped into a render-scaled pane's space.
  InputEvent paneEvent(PanePtr const& pane, InputEvent const& event) const;
  Vec2I calculateNewInterfacePosition(PanePtr const& pane, float interfaceScaleRatio) const;
  // Mobile: gives a free-floating window the render scale that fits it on
  // screen (mobileWindowFitScale) and keeps it inside the screen.
  void fitPaneToWindow(PanePtr const& pane);
  bool dismiss(PanePtr const& pane);
  bool handleUiNavigation(UiNavigationDirection direction);
  void collectUiNavigationCandidates(Widget* widget, List<UiNavigationCandidate>& candidates, bool includeSelf, Maybe<RectI> selectableAncestorRect = {}, float scale = 1.0f) const;
  bool uiNavigationCandidateWidget(Widget* widget) const;
  Maybe<UiNavigationCandidate> chooseUiNavigationCandidate(List<UiNavigationCandidate> const& candidates, UiNavigationDirection direction) const;
  Vec2I uiNavigationOrigin(UiNavigationDirection direction) const;
  Vec2I uiNavigationSelectedCenter() const;
  InputEvent uiNavigationMouseEvent(InputEvent const& event) const;
  void clearUiNavigationTextInputFocus();
  void clearInvalidUiSelection();
  void drawUiSelection() const;

  GuiContext* m_context;
  float m_prevInterfaceScale;

  // Under-load pane render replay cache: pane rendering is immediate-mode (a
  // full widget-tree walk emitting primitives every frame) and costs
  // ~15-20ms/frame of HUD on weak hardware even when nothing on screen
  // changed. When this instance is measurably struggling (see underLoad in
  // render()), each pane is freshly rendered only every 3rd frame and its
  // recorded primitives (with scissor state) are replayed in between --
  // identical output, just up to 2 frames stale, and only ever engaged below
  // ~20fps where UI staleness of ~100-150ms is imperceptible next to the
  // frame stutter itself.
  struct PaneRenderRecording {
    List<Renderer::RecordedSegment> segments;
    int64_t frame = 0;
    // Where the pane was drawn; a pane that has moved since (being dragged)
    // renders fresh instead of replaying, so it follows the finger every frame.
    Vec2I origin;
  };
  HashMap<Pane*, PaneRenderRecording> m_paneRenderCache;
  // Phones: the two windows last placed side by side (an inventory and the
  // container, merchant or crafting window opened with it), with the scale
  // each was given so that both fit. Paired windows keep that scale, and
  // ignore their own preferred scale, until one of them is dismissed.
  HashMap<Pane*, float> m_pairedPaneScale;
  // Set by cursorHidden until the cursor moves visibly again: no tooltips.
  bool m_cursorHidden = false;
  int64_t m_paneRenderFrame = 0;
  bool m_forceReplay = false;
  uint64_t m_displayedPanesVersion = 0;
  int64_t m_lastRenderTimeUs = 0;
  // Smoothed frame interval, and whether windows are being drawn with
  // alternate-frame replay (latched until every window closes).
  float m_frameGapAvgUs = 0.0f;
  bool m_windowReplay = false;

  // Under-load pane update() throttle state (see update()).
  int64_t m_lastUpdateTimeUs = 0;
  int64_t m_updateCounter = 0;
  float m_pendingUpdateDt = 0.0f;

  // Map of each pane layer, where the 0th pane is the topmost pane in each layer.
  Map<PaneLayer, OrderedMap<PanePtr, DismissCallback>> m_displayedPanes;

  WidgetPtr m_backgroundWidget;

  float m_tooltipMouseoverRadius;
  Vec2I m_tooltipMouseOffset;
  GameTimer m_tooltipShowTimer;
  Vec2I m_tooltipLastMousePos;
  Vec2I m_tooltipInitialPosition;
  PanePtr m_activeTooltip;
  PanePtr m_tooltipParentPane;

  Maybe<TouchTarget> m_touchTarget;
  bool m_dispatchingTouch = false;

  // Touch swipe scrolling: a finger that lands in a scroll area is held back
  // until it either moves (the content follows the finger, then keeps going
  // with some momentum) or lifts / rests in place (then the press is replayed
  // as a normal tap, so buttons and slots inside the area still work).
  struct TouchSwipe {
    PanePtr pane;
    ScrollAreaPtr area;
    InputEvent down;
    Vec2I start;
    Vec2I startOffset;
    double startTime = 0.0;
    bool scrolling = false;
    bool released = false; // the press was replayed: the finger acts normally
    Vec2F velocity;
    Vec2I lastPosition;
    double lastTime = 0.0;
  };
  Maybe<bool> handleTouchSwipe(InputEvent const& event);
  void replaySwipePress();
  Maybe<TouchSwipe> m_touchSwipe;
  bool m_replayingSwipe = false;
  ScrollAreaPtr m_flingArea;
  Vec2F m_flingVelocity;
  Vec2F m_flingOffset;

  bool m_hasUiSelection = false;
  bool m_sendingUiNavigationMouseMove = false;
  bool m_sendingUiNavigationMouseButton = false;
  Widget const* m_uiSelectionWidget = nullptr;
  RectI m_uiSelectionRect;
};

}
