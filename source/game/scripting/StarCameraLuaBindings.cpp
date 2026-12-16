#include "StarCameraLuaBindings.hpp"
#include "StarLuaConverters.hpp"
#include "StarWorldCamera.hpp"
#include "StarRoot.hpp"
#include "StarGameTypes.hpp"

namespace Star {

LuaCallbacks LuaBindings::makeCameraCallbacks(WorldCamera* camera) {
  LuaCallbacks callbacks;

  callbacks.registerCallbackWithSignature<Vec2F>("position", bind(&WorldCamera::centerWorldPosition, camera));
  // Scripts see and set the player's zoom level. The camera also carries the
  // thermal render-scale factor (RenderZoomMultiplier), which must not leak
  // into the saved zoomLevel when a script reads the ratio and writes it back.
  callbacks.registerCallback("pixelRatio", [camera]() -> float {
    float multiplier = RenderZoomMultiplier > 0.0f ? RenderZoomMultiplier : 1.0f;
    return camera->pixelRatio() / multiplier;
  });
  callbacks.registerCallback("setPixelRatio", [camera](float pixelRatio, Maybe<bool> smooth) {
    float multiplier = RenderZoomMultiplier > 0.0f ? RenderZoomMultiplier : 1.0f;
    if (smooth.value())
      camera->setTargetPixelRatio(pixelRatio * multiplier);
    else
      camera->setPixelRatio(pixelRatio * multiplier);
    Root::singleton().configuration()->set("zoomLevel", pixelRatio);
  });

  callbacks.registerCallbackWithSignature<Vec2U>("screenSize", bind(&WorldCamera::screenSize, camera));
  callbacks.registerCallbackWithSignature<RectF>("worldScreenRect", bind(&WorldCamera::worldScreenRect, camera));
  callbacks.registerCallbackWithSignature<RectI>("worldTileRect", bind(&WorldCamera::worldTileRect, camera));
  callbacks.registerCallbackWithSignature<Vec2F>("tileMinScreen", bind(&WorldCamera::tileMinScreen, camera));
  callbacks.registerCallbackWithSignature<Vec2F, Vec2F>("screenToWorld", bind(&WorldCamera::screenToWorld, camera, _1));
  callbacks.registerCallbackWithSignature<Vec2F, Vec2F>("worldToScreen", bind(&WorldCamera::worldToScreen, camera, _1));

  return callbacks;
}

}
