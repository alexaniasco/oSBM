#include "StarAndroidPerformance.hpp"
#include "StarLogging.hpp"
#include "StarThread.hpp"

#include "SDL3/SDL_system.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <dlfcn.h>
#include <jni.h>
#include <mutex>
#include <unistd.h>

namespace Star {

namespace {

// --- NDK functions resolved at runtime (minSdk is 26; these are API 30-34) ---

struct AThermalManager;
struct APerformanceHintManager;
struct APerformanceHintSession;

using AThermal_acquireManager_t = AThermalManager* (*)();
using AThermal_getCurrentThermalStatus_t = int (*)(AThermalManager*);
using AThermal_getThermalHeadroom_t = float (*)(AThermalManager*, int);
using APerformanceHint_getManager_t = APerformanceHintManager* (*)();
using APerformanceHint_createSession_t = APerformanceHintSession* (*)(APerformanceHintManager*, int32_t const*, size_t, int64_t);
using APerformanceHint_updateTargetWorkDuration_t = int (*)(APerformanceHintSession*, int64_t);
using APerformanceHint_reportActualWorkDuration_t = int (*)(APerformanceHintSession*, int64_t);
using APerformanceHint_closeSession_t = void (*)(APerformanceHintSession*);

struct NdkFunctions {
  AThermal_acquireManager_t thermalAcquire = nullptr;
  AThermal_getCurrentThermalStatus_t thermalStatus = nullptr;
  AThermal_getThermalHeadroom_t thermalHeadroom = nullptr;
  APerformanceHint_getManager_t hintGetManager = nullptr;
  APerformanceHint_createSession_t hintCreate = nullptr;
  APerformanceHint_updateTargetWorkDuration_t hintUpdateTarget = nullptr;
  APerformanceHint_reportActualWorkDuration_t hintReport = nullptr;
  APerformanceHint_closeSession_t hintClose = nullptr;

  NdkFunctions() {
    void* lib = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib)
      return;
    thermalAcquire = (AThermal_acquireManager_t)dlsym(lib, "AThermal_acquireManager");
    thermalStatus = (AThermal_getCurrentThermalStatus_t)dlsym(lib, "AThermal_getCurrentThermalStatus");
    thermalHeadroom = (AThermal_getThermalHeadroom_t)dlsym(lib, "AThermal_getThermalHeadroom");
    hintGetManager = (APerformanceHint_getManager_t)dlsym(lib, "APerformanceHint_getManager");
    hintCreate = (APerformanceHint_createSession_t)dlsym(lib, "APerformanceHint_createSession");
    hintUpdateTarget = (APerformanceHint_updateTargetWorkDuration_t)dlsym(lib, "APerformanceHint_updateTargetWorkDuration");
    hintReport = (APerformanceHint_reportActualWorkDuration_t)dlsym(lib, "APerformanceHint_reportActualWorkDuration");
    hintClose = (APerformanceHint_closeSession_t)dlsym(lib, "APerformanceHint_closeSession");
    // libandroid.so stays loaded for the process lifetime; never dlclose.
  }

  bool hasHints() const {
    return hintGetManager && hintCreate && hintUpdateTarget && hintReport && hintClose;
  }
};

NdkFunctions const& ndk() {
  static NdkFunctions const functions;
  return functions;
}

AThermalManager* thermalManager() {
  static AThermalManager* const manager = ndk().thermalAcquire ? ndk().thermalAcquire() : nullptr;
  return manager;
}

// --- JNI helpers (same lookup pattern as StarAndroidFileAccessBridge) ---

jclass mainActivityClass(JNIEnv* env) {
  jobject activity = reinterpret_cast<jobject>(SDL_GetAndroidActivity());
  if (!activity)
    return nullptr;
  jclass cls = env->GetObjectClass(activity);
  env->DeleteLocalRef(activity);
  return cls;
}

bool clearJniException(JNIEnv* env) {
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    return true;
  }
  return false;
}

// --- ADPF session state (game loop thread only) ---

struct HintSession {
  APerformanceHintSession* session = nullptr;
  uint64_t threadGeneration = ~uint64_t(0);
  int ownerTid = 0;
  int64_t targetNanos = 0;
  bool unsupportedLogged = false;
};

HintSession& hintSession() {
  static HintSession state;
  return state;
}

std::mutex s_displayMutex;
float s_requestedFrameRate = -1.0f;

}

void AndroidPerformance::requestDisplayFrameRate(float fps) {
  fps = std::max(0.0f, fps);
  {
    std::lock_guard<std::mutex> lock(s_displayMutex);
    if (std::fabs(fps - s_requestedFrameRate) < 0.01f)
      return;
  }

  JNIEnv* env = reinterpret_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  if (!env)
    return;
  jclass cls = mainActivityClass(env);
  if (!cls)
    return;
  bool sent = false;
  jmethodID method = env->GetStaticMethodID(cls, "setTargetFrameRate", "(F)V");
  if (method) {
    env->CallStaticVoidMethod(cls, method, (jfloat)fps);
    sent = !clearJniException(env);
  } else {
    clearJniException(env);
  }
  env->DeleteLocalRef(cls);

  // Only remember the rate once Java has it, so a failed request (activity
  // not ready yet) is retried on the next call instead of being dropped.
  if (sent) {
    std::lock_guard<std::mutex> lock(s_displayMutex);
    s_requestedFrameRate = fps;
  }
}

void AndroidPerformance::touchHaptic() {
  JNIEnv* env = reinterpret_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  if (!env)
    return;
  jclass cls = mainActivityClass(env);
  if (!cls)
    return;
  jmethodID method = env->GetStaticMethodID(cls, "performTouchHaptic", "()V");
  if (method)
    env->CallStaticVoidMethod(cls, method);
  clearJniException(env);
  env->DeleteLocalRef(cls);
}

float AndroidPerformance::displayRefreshRate() {
  JNIEnv* env = reinterpret_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  if (!env)
    return 0.0f;
  jclass cls = mainActivityClass(env);
  if (!cls)
    return 0.0f;
  float rate = 0.0f;
  jmethodID method = env->GetStaticMethodID(cls, "getDisplayRefreshRate", "()F");
  if (method)
    rate = (float)env->CallStaticFloatMethod(cls, method);
  if (clearJniException(env))
    rate = 0.0f;
  env->DeleteLocalRef(cls);
  return std::isfinite(rate) && rate > 0.0f ? rate : 0.0f;
}

std::vector<float> AndroidPerformance::supportedRefreshRates() {
  std::vector<float> rates;
  JNIEnv* env = reinterpret_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  if (!env)
    return rates;
  jclass cls = mainActivityClass(env);
  if (!cls)
    return rates;
  jmethodID method = env->GetStaticMethodID(cls, "getSupportedRefreshRates", "()[F");
  jfloatArray result = method ? (jfloatArray)env->CallStaticObjectMethod(cls, method) : nullptr;
  if (!clearJniException(env) && result) {
    jsize count = env->GetArrayLength(result);
    rates.resize((size_t)std::max<jsize>(0, count));
    if (count > 0)
      env->GetFloatArrayRegion(result, 0, count, rates.data());
    if (clearJniException(env))
      rates.clear();
  }
  if (result)
    env->DeleteLocalRef(result);
  env->DeleteLocalRef(cls);
  return rates;
}

Maybe<float> AndroidPerformance::thermalHeadroom(int forecastSeconds) {
  AThermalManager* manager = thermalManager();
  if (!manager)
    return {};

  if (ndk().thermalHeadroom) {
    float headroom = ndk().thermalHeadroom(manager, std::clamp(forecastSeconds, 0, 60));
    // NaN: unsupported, or queried more often than the platform allows.
    if (std::isfinite(headroom) && headroom >= 0.0f)
      return headroom;
  }

  if (ndk().thermalStatus) {
    // AThermalStatus: 0 none, 1 light, 2 moderate, 3 severe, 4 critical,
    // 5 emergency, 6 shutdown; -1 error. Map onto the headroom scale.
    switch (ndk().thermalStatus(manager)) {
      case 0: return 0.5f;
      case 1: return 0.85f;
      case 2: return 0.95f;
      case 3: return 1.0f;
      case 4:
      case 5:
      case 6: return 1.1f;
      default: break;
    }
  }
  return {};
}

void AndroidPerformance::reportFrameWork(double workSeconds, double targetSeconds) {
  auto const& functions = ndk();
  auto& state = hintSession();
  if (!functions.hasHints()) {
    if (!state.unsupportedLogged) {
      state.unsupportedLogged = true;
      Logger::info("[perf-adpf] performance hint API unavailable on this device");
    }
    return;
  }
  if (!(workSeconds > 0.0) || !(targetSeconds > 0.0))
    return;

  int64_t targetNanos = (int64_t)(targetSeconds * 1e9);
  int ownerTid = (int)gettid();
  uint64_t generation = 0;
  std::vector<int> workers = Thread::frameCriticalThreadIds(&generation);

  // Rebuild when the thread set or owner changed. A failed creation is not
  // retried until the set changes again (avoids per-frame churn and log spam).
  if (generation != state.threadGeneration || ownerTid != state.ownerTid) {
    if (state.session) {
      functions.hintClose(state.session);
      state.session = nullptr;
    }
    std::vector<int32_t> tids;
    tids.push_back(ownerTid);
    for (int tid : workers) {
      if (tid != ownerTid)
        tids.push_back(tid);
    }
    APerformanceHintManager* manager = functions.hintGetManager();
    if (manager)
      state.session = functions.hintCreate(manager, tids.data(), tids.size(), targetNanos);
    state.threadGeneration = generation;
    state.ownerTid = ownerTid;
    state.targetNanos = targetNanos;
    Logger::info("[perf-adpf] hint session {} for {} threads, target {:.2f}ms",
        state.session ? "created" : "unavailable", tids.size(), targetSeconds * 1000.0);
  }
  if (!state.session)
    return;

  if (targetNanos != state.targetNanos) {
    functions.hintUpdateTarget(state.session, targetNanos);
    state.targetNanos = targetNanos;
  }
  functions.hintReport(state.session, std::max<int64_t>(1, (int64_t)(workSeconds * 1e9)));
}

void AndroidPerformance::closeHintSession() {
  auto& state = hintSession();
  if (state.session && ndk().hintClose)
    ndk().hintClose(state.session);
  state.session = nullptr;
  state.threadGeneration = ~uint64_t(0);
  state.ownerTid = 0;
  state.targetNanos = 0;
}

}
