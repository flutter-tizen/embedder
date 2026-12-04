// Copyright 2020 Samsung Electronics Co., Ltd. All rights reserved.
// Copyright 2013 The Flutter Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "public/flutter_tizen.h"

#include "flutter/shell/platform/common/client_wrapper/include/flutter/plugin_registrar.h"
#include "flutter/shell/platform/common/client_wrapper/include/flutter/standard_message_codec.h"
#include "flutter/shell/platform/common/incoming_message_dispatcher.h"
#include "flutter/shell/platform/embedder/embedder.h"
#include "flutter/shell/platform/tizen/flutter_project_bundle.h"
#include "flutter/shell/platform/tizen/flutter_tizen_engine.h"
#include "flutter/shell/platform/tizen/flutter_tizen_view.h"
#include "flutter/shell/platform/tizen/logger.h"
#include "flutter/shell/platform/tizen/public/flutter_platform_view.h"
#include "flutter/shell/platform/tizen/tizen_window.h"
#ifdef USE_TCORE_WL
#include "flutter/shell/platform/tizen/tizen_window_tcore_wl.h"
#else
#include "flutter/shell/platform/tizen/tizen_window_ecore_wl2.h"
#endif

namespace {

// Returns the engine corresponding to the given opaque API handle.
flutter::FlutterTizenEngine* EngineFromHandle(FlutterDesktopEngineRef ref) {
  return reinterpret_cast<flutter::FlutterTizenEngine*>(ref);
}

// Returns the opaque API handle for the given engine instance.
FlutterDesktopEngineRef HandleForEngine(flutter::FlutterTizenEngine* engine) {
  return reinterpret_cast<FlutterDesktopEngineRef>(engine);
}

// Returns the view corresponding to the given opaque API handle.
flutter::FlutterTizenView* ViewFromHandle(FlutterDesktopViewRef view) {
  return reinterpret_cast<flutter::FlutterTizenView*>(view);
}

// Returns the texture registrar corresponding to the given opaque API handle.
flutter::FlutterTizenTextureRegistrar* TextureRegistrarFromHandle(
    FlutterDesktopTextureRegistrarRef ref) {
  return reinterpret_cast<flutter::FlutterTizenTextureRegistrar*>(ref);
}

// Returns the opaque API handle for the given texture registrar instance.
FlutterDesktopTextureRegistrarRef HandleForTextureRegistrar(
    flutter::FlutterTizenTextureRegistrar* registrar) {
  return reinterpret_cast<FlutterDesktopTextureRegistrarRef>(registrar);
}

FlutterDesktopViewRef HandleForView(flutter::FlutterTizenView* view) {
  return reinterpret_cast<FlutterDesktopViewRef>(view);
}

}  // namespace

FlutterDesktopEngineRef FlutterDesktopEngineCreate(
    const FlutterDesktopEngineProperties& engine_properties) {
  flutter::FlutterProjectBundle project(engine_properties);
  if (project.HasArgument("--verbose-logging")) {
    flutter::Logger::SetLoggingLevel(flutter::kLogLevelDebug);
  }
  std::string logging_port;
  if (project.GetArgumentValue("--tizen-logging-port", &logging_port)) {
    flutter::Logger::SetLoggingPort(std::stoi(logging_port));
  }
  flutter::Logger::Start();

  auto engine = std::make_unique<flutter::FlutterTizenEngine>(project);
  return HandleForEngine(engine.release());
}

bool FlutterDesktopEngineRun(const FlutterDesktopEngineRef engine) {
  flutter::FlutterTizenEngine* tizen_engine = EngineFromHandle(engine);
  if (!tizen_engine->RunEngine()) {
    return false;
  }
  if (tizen_engine->view()) {
    tizen_engine->view()->SendInitialGeometry();
  }
  return true;
}

FlutterDesktopEngineRef FlutterDesktopEngineSpawn(
    FlutterDesktopEngineRef parent,
    const FlutterDesktopSpawnConfig& config) {
  flutter::FlutterTizenEngine* parent_engine = EngineFromHandle(parent);
  if (parent_engine == nullptr) {
    return nullptr;
  }

  auto engine =
      std::make_unique<flutter::FlutterTizenEngine>(parent_engine->project());
  if (!FlutterDesktopEngineSpawnInto(parent, HandleForEngine(engine.get()),
                                     config)) {
    return nullptr;
  }
  return HandleForEngine(engine.release());
}

bool FlutterDesktopEngineSpawnInto(FlutterDesktopEngineRef parent,
                                   FlutterDesktopEngineRef child,
                                   const FlutterDesktopSpawnConfig& config) {
  flutter::FlutterTizenEngine* parent_engine = EngineFromHandle(parent);
  flutter::FlutterTizenEngine* child_engine = EngineFromHandle(child);
  if (parent_engine == nullptr || child_engine == nullptr) {
    return false;
  }
  if (!child_engine->SpawnEngine(parent_engine, config)) {
    return false;
  }
  if (child_engine->view()) {
    child_engine->view()->SendInitialGeometry();
  }
  flutter::Logger::Start();
  return true;
}

void FlutterDesktopEngineShutdown(FlutterDesktopEngineRef engine_ref) {
  flutter::FlutterTizenEngine* engine = EngineFromHandle(engine_ref);
  engine->StopEngine();
  delete engine;
  flutter::Logger::Stop();
}

FlutterDesktopViewRef FlutterDesktopPluginRegistrarGetView(
    FlutterDesktopPluginRegistrarRef registrar) {
  return HandleForView(registrar->engine->view());
}

void FlutterDesktopPluginRegistrarEnableInputBlocking(
    FlutterDesktopPluginRegistrarRef registrar,
    const char* channel) {
  registrar->engine->message_dispatcher()->EnableInputBlockingForChannel(
      channel);
}

FlutterDesktopPluginRegistrarRef FlutterDesktopEngineGetPluginRegistrar(
    FlutterDesktopEngineRef engine,
    const char* plugin_name) {
  // Currently, one registrar acts as the registrar for all plugins, so the
  // name is ignored. It is part of the API to reduce churn in the future when
  // aligning more closely with the Flutter registrar system.
  return EngineFromHandle(engine)->plugin_registrar();
}

FlutterDesktopMessengerRef FlutterDesktopEngineGetMessenger(
    FlutterDesktopEngineRef engine) {
  return EngineFromHandle(engine)->messenger();
}

FlutterDesktopMessengerRef FlutterDesktopPluginRegistrarGetMessenger(
    FlutterDesktopPluginRegistrarRef registrar) {
  return registrar->engine->messenger();
}

void FlutterDesktopPluginRegistrarSetDestructionHandler(
    FlutterDesktopPluginRegistrarRef registrar,
    FlutterDesktopOnPluginRegistrarDestroyed callback) {
  registrar->engine->AddPluginRegistrarDestructionCallback(callback, registrar);
}

bool FlutterDesktopMessengerSend(FlutterDesktopMessengerRef messenger,
                                 const char* channel,
                                 const uint8_t* message,
                                 const size_t message_size) {
  return FlutterDesktopMessengerSendWithReply(messenger, channel, message,
                                              message_size, nullptr, nullptr);
}

bool FlutterDesktopMessengerSendWithReply(FlutterDesktopMessengerRef messenger,
                                          const char* channel,
                                          const uint8_t* message,
                                          const size_t message_size,
                                          const FlutterDesktopBinaryReply reply,
                                          void* user_data) {
  return messenger->engine->SendPlatformMessage(channel, message, message_size,
                                                reply, user_data);
}

void FlutterDesktopMessengerSendResponse(
    FlutterDesktopMessengerRef messenger,
    const FlutterDesktopMessageResponseHandle* handle,
    const uint8_t* data,
    size_t data_length) {
  messenger->engine->SendPlatformMessageResponse(handle, data, data_length);
}

void FlutterDesktopMessengerSetCallback(FlutterDesktopMessengerRef messenger,
                                        const char* channel,
                                        FlutterDesktopMessageCallback callback,
                                        void* user_data) {
  messenger->engine->message_dispatcher()->SetMessageCallback(channel, callback,
                                                              user_data);
}

void FlutterDesktopEngineNotifyAppControl(FlutterDesktopEngineRef engine,
                                          void* app_control) {
  EngineFromHandle(engine)->app_control_channel()->NotifyAppControl(
      app_control);
}

void FlutterDesktopEngineNotifyLocaleChange(FlutterDesktopEngineRef engine) {
  EngineFromHandle(engine)->SetupLocales();
}

void FlutterDesktopEngineNotifyLowMemoryWarning(
    FlutterDesktopEngineRef engine) {
  EngineFromHandle(engine)->NotifyLowMemoryWarning();
}

void FlutterDesktopEngineNotifyAppIsInactive(FlutterDesktopEngineRef engine) {
  flutter::FlutterTizenEngine* tizen_engine = EngineFromHandle(engine);
  tizen_engine->lifecycle_channel()->AppIsInactive();
  if (tizen_engine->view()) {
    tizen_engine->view()->OnFocus(kUnfocused);
  }
}

void FlutterDesktopEngineNotifyAppIsResumed(FlutterDesktopEngineRef engine) {
  flutter::FlutterTizenEngine* tizen_engine = EngineFromHandle(engine);
  tizen_engine->lifecycle_channel()->AppIsResumed();
  if (tizen_engine->view()) {
    tizen_engine->view()->OnFocus(kFocused);
  }
}

void FlutterDesktopEngineNotifyAppIsPaused(FlutterDesktopEngineRef engine) {
  flutter::FlutterTizenEngine* tizen_engine = EngineFromHandle(engine);
  tizen_engine->lifecycle_channel()->AppIsPaused();
  if (tizen_engine->view()) {
    tizen_engine->view()->OnFocus(kUnfocused);
  }
}

void FlutterDesktopEngineNotifyAppIsDetached(FlutterDesktopEngineRef engine) {
  EngineFromHandle(engine)->lifecycle_channel()->AppIsDetached();
}

FlutterDesktopViewRef FlutterDesktopViewCreateFromNewWindowNonOwning(
    const FlutterDesktopWindowProperties& window_properties,
    FlutterDesktopEngineRef ref) {
  flutter::FlutterTizenEngine* engine = EngineFromHandle(ref);
  if (!engine) {
    return nullptr;
  }
  if (engine->view()) {
    FT_LOG(Error) << "The engine already has an attached view.";
    return nullptr;
  }
  if (!engine->IsViewRendererCompatible(window_properties.renderer_type)) {
    FT_LOG(Error) << "The requested view renderer is incompatible with the "
                     "renderer configuration of the running engine.";
    return nullptr;
  }
  flutter::TizenGeometry geometry = {window_properties.x, window_properties.y,
                                     window_properties.width,
                                     window_properties.height};
  std::unique_ptr<flutter::TizenWindow> window;

#ifdef USE_TCORE_WL
  window = std::make_unique<flutter::TizenWindowTcoreWl>(
      geometry, window_properties.transparent, window_properties.focusable,
      window_properties.top_level, window_properties.pointing_device_support,
      window_properties.floating_menu_support, window_properties.window_handle,
      window_properties.renderer_type == kEVulkan);
#else
  window = std::make_unique<flutter::TizenWindowEcoreWl2>(
      geometry, window_properties.transparent, window_properties.focusable,
      window_properties.top_level, window_properties.pointing_device_support,
      window_properties.floating_menu_support, window_properties.window_handle,
      window_properties.renderer_type == kEVulkan);
#endif

  auto view = std::make_unique<flutter::FlutterTizenView>(
      flutter::kImplicitViewId, std::move(window), engine,
      window_properties.renderer_type, window_properties.user_pixel_ratio);
  if (!engine->renderer() || !engine->renderer()->IsValid()) {
    FT_LOG(Error) << "Failed to initialize the view renderer.";
    return nullptr;
  }
  if (engine->IsRunning()) {
    view->SendInitialGeometry();
  }
  return reinterpret_cast<FlutterDesktopViewRef>(view.release());
}

void FlutterDesktopViewDestroy(FlutterDesktopViewRef view_ref) {
  flutter::FlutterTizenView* view = ViewFromHandle(view_ref);
  delete view;
}

FlutterDesktopViewRef FlutterDesktopViewCreateFromNewWindow(
    const FlutterDesktopWindowProperties& window_properties,
    FlutterDesktopEngineRef engine) {
  flutter::TizenGeometry window_geometry = {
      window_properties.x, window_properties.y, window_properties.width,
      window_properties.height};

  std::unique_ptr<flutter::TizenWindow> window;

#ifdef USE_TCORE_WL
  window = std::make_unique<flutter::TizenWindowTcoreWl>(
      window_geometry, window_properties.transparent,
      window_properties.focusable, window_properties.top_level,
      window_properties.pointing_device_support,
      window_properties.floating_menu_support, window_properties.window_handle,
      window_properties.renderer_type == kEVulkan);
#else
  window = std::make_unique<flutter::TizenWindowEcoreWl2>(
      window_geometry, window_properties.transparent,
      window_properties.focusable, window_properties.top_level,
      window_properties.pointing_device_support,
      window_properties.floating_menu_support, window_properties.window_handle,
      window_properties.renderer_type == kEVulkan);
#endif

  auto view = std::make_unique<flutter::FlutterTizenView>(
      flutter::kImplicitViewId, std::move(window),
      std::unique_ptr<flutter::FlutterTizenEngine>(EngineFromHandle(engine)),
      window_properties.renderer_type, window_properties.user_pixel_ratio);

  if (!view->engine()->IsRunning()) {
    if (!view->engine()->RunEngine()) {
      return nullptr;
    }
  }

  view->SendInitialGeometry();

  return HandleForView(view.release());
}

void* FlutterDesktopViewGetNativeHandle(FlutterDesktopViewRef view_ref) {
  flutter::FlutterTizenView* view = ViewFromHandle(view_ref);
  return view->tizen_view()->GetNativeHandle();
}

uint32_t FlutterDesktopViewGetResourceId(FlutterDesktopViewRef view_ref) {
  flutter::FlutterTizenView* view = ViewFromHandle(view_ref);
  return view->tizen_view()->GetResourceId();
}

void FlutterDesktopRegisterViewFactory(
    FlutterDesktopPluginRegistrarRef registrar,
    const char* view_type,
    std::unique_ptr<PlatformViewFactory> view_factory) {
  registrar->engine->view()->platform_view_channel()->ViewFactories().insert(
      std::pair<std::string, std::unique_ptr<PlatformViewFactory>>(
          view_type, std::move(view_factory)));
}

FlutterDesktopTextureRegistrarRef FlutterDesktopRegistrarGetTextureRegistrar(
    FlutterDesktopPluginRegistrarRef registrar) {
  return HandleForTextureRegistrar(registrar->engine->texture_registrar());
}

int64_t FlutterDesktopTextureRegistrarRegisterExternalTexture(
    FlutterDesktopTextureRegistrarRef texture_registrar,
    const FlutterDesktopTextureInfo* texture_info) {
  return TextureRegistrarFromHandle(texture_registrar)
      ->RegisterTexture(texture_info);
}

void FlutterDesktopTextureRegistrarUnregisterExternalTexture(
    FlutterDesktopTextureRegistrarRef texture_registrar,
    int64_t texture_id,
    void (*callback)(void* user_data),
    void* user_data) {
  TextureRegistrarFromHandle(texture_registrar)
      ->UnregisterTexture(texture_id, callback, user_data);
}

bool FlutterDesktopTextureRegistrarMarkExternalTextureFrameAvailable(
    FlutterDesktopTextureRegistrarRef texture_registrar,
    int64_t texture_id) {
  return TextureRegistrarFromHandle(texture_registrar)
      ->MarkTextureFrameAvailable(texture_id);
}

FlutterDesktopMessengerRef FlutterDesktopMessengerAddRef(
    FlutterDesktopMessengerRef messenger) {
  return messenger;
}

void FlutterDesktopMessengerRelease(FlutterDesktopMessengerRef messenger) {}

bool FlutterDesktopMessengerIsAvailable(FlutterDesktopMessengerRef messenger) {
  return messenger->engine != nullptr;
}

FlutterDesktopMessengerRef FlutterDesktopMessengerLock(
    FlutterDesktopMessengerRef messenger) {
  return messenger;
}

void FlutterDesktopMessengerUnlock(FlutterDesktopMessengerRef messenger) {}
