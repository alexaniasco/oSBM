#pragma once

#include "StarMaybe.hpp"

#include <vector>

namespace Star {

// Android power/thermal plumbing for the game loop. Every entry point is
// safe to call on any Android version: the NDK thermal (API 30/31) and
// performance-hint (ADPF, API 33) functions are resolved from libandroid.so
// at runtime, and the Java display helpers in MainActivity are reached over
// JNI. On older devices or failure the calls degrade to no-ops / nothing.
class AndroidPerformance {
public:
  // Ask the activity to put the panel in the display mode that matches the
  // given frame-rate cap (60 -> 60 Hz, 45 -> 90 Hz when available). 0 means
  // uncapped: the fastest mode. Cheap to call repeatedly; only changes are
  // forwarded to Java.
  static void requestDisplayFrameRate(float fps);

  // Current panel refresh rate in Hz, or 0 when unknown. JNI call: poll it
  // occasionally, not every frame.
  static float displayRefreshRate();

  // Refresh rates the panel supports at its current resolution.
  static std::vector<float> supportedRefreshRates();

  // Thermal headroom: 0 = cool, 1.0 = the point where the OS starts
  // throttling, above 1 = throttling. Forecast `forecastSeconds` ahead.
  // Falls back to a coarse value derived from the thermal status on API 30,
  // and is nothing on older devices. The platform rate-limits headroom
  // queries (about once per second): poll every couple of seconds.
  static Maybe<float> thermalHeadroom(int forecastSeconds);

  // ADPF: report the main thread's CPU work for the frame that just ended
  // (excluding swap/vsync waits and pacing sleeps) and the frame target. The
  // session spans the calling thread plus Thread::frameCriticalThreadIds()
  // and is rebuilt when that set changes. Lets the scheduler run the game on
  // the lowest cores/clocks that still meet the target instead of boosting
  // to maximum -- the main source of sustained heat.
  static void reportFrameWork(double workSeconds, double targetSeconds);

  // Drop the hint session (on leaving the game loop).
  static void closeHintSession();

  // A short haptic tick (the system's "virtual key" feedback, which honours
  // the user's touch-vibration setting) for interface button presses.
  static void touchHaptic();
};

}
