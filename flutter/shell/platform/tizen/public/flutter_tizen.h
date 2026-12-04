// Copyright 2020 Samsung Electronics Co., Ltd. All rights reserved.
// Copyright 2013 The Flutter Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef FLUTTER_SHELL_PLATFORM_TIZEN_PUBLIC_FLUTTER_TIZEN_H_
#define FLUTTER_SHELL_PLATFORM_TIZEN_PUBLIC_FLUTTER_TIZEN_H_

#include <stddef.h>
#include <stdint.h>

#include "flutter_export.h"
#include "flutter_messenger.h"
#include "flutter_plugin_registrar.h"

#if defined(__cplusplus)
extern "C" {
#endif

// Opaque reference to a Flutter engine instance.
struct FlutterDesktopEngine;
typedef struct FlutterDesktopEngine* FlutterDesktopEngineRef;

// Opaque reference to a Flutter view instance.
struct FlutterDesktopView;
typedef struct FlutterDesktopView* FlutterDesktopViewRef;

typedef enum {
  // The renderer based on EGL.
  kEGL,
  // The renderer based on Vulkan.
  kEVulkan
} FlutterDesktopRendererType;

typedef enum {
  // No external output.
  kNone,
  // Display to the HDMI external output.
  kHDMI,
} FlutterDesktopExternalOutputType;

// Configures the thread policy for running the UI isolate.
typedef enum {
  // Default value. Currently run the UI isolate on platform thread.
  kDefault,
  // Run the UI isolate on platform thread.
  kRunOnPlatformThread,
  // Run the UI isolate on a separate thread.
  kRunOnSeparateThread,
} FlutterDesktopUIThreadPolicy;

// Properties for configuring the initial settings of a Flutter window.
typedef struct {
  // The x-coordinate of the top left corner of the window.
  int32_t x;
  // The y-coordinate of the top left corner of the window.
  int32_t y;
  // The width of the window, or the maximum width if the value is zero.
  int32_t width;
  // The height of the window, or the maximum height if the value is zero.
  int32_t height;
  // Whether the window should have a transparent background or not.
  bool transparent;
  // Whether the window should be focusable or not.
  bool focusable;
  // Whether the window should be on top layer or not.
  bool top_level;
  // The renderer type of the engine.
  FlutterDesktopRendererType renderer_type;
  // The user-defined pixel ratio.
  double user_pixel_ratio;
  // The precreated window handle.
  void* window_handle;
  // Whether the app should be supported pointing device(mouse) or not.
  bool pointing_device_support;
  // Whether the app should be supported floating menu or not.
  bool floating_menu_support;
} FlutterDesktopWindowProperties;

// Properties for configuring a Flutter engine instance.
typedef struct {
  // The path to the flutter_assets folder for the application to be run.
  const char* assets_path;
  // The path to the icudtl.dat file for the version of Flutter you are using.
  const char* icu_data_path;
  // The path to the AOT libary file for your application, if any.
  const char* aot_library_path;
  // The switches to pass to the Flutter engine.
  //
  // See: https://github.com/flutter/engine/blob/master/shell/common/switches.h
  // for details. Not all arguments will apply.
  const char** switches;
  // The number of elements in |switches|.
  size_t switches_count;
  // The optional entrypoint in the Dart project. If the value is null or
  // empty, defaults to main().
  const char* entrypoint;
  // Number of elements in the array passed in as dart_entrypoint_argv.
  int dart_entrypoint_argc;
  // Array of Dart entrypoint arguments. This is deep copied during the call
  // to FlutterDesktopRunEngine.
  const char** dart_entrypoint_argv;
  // Policy for the thread that runs UI isolate.
  FlutterDesktopUIThreadPolicy ui_thread_policy;
} FlutterDesktopEngineProperties;

// Configuration used to spawn an engine from a running parent engine.
typedef struct {
  // The size of this struct. Must be sizeof(FlutterDesktopSpawnConfig).
  size_t struct_size;

  // The Dart entrypoint to run. Null or empty defaults to main().
  const char* dart_entrypoint;

  // The library containing the Dart entrypoint. Null or empty selects the root
  // library. An entrypoint must be specified when a library is specified.
  const char* dart_entrypoint_library;

  // The initial route of the spawned engine. Null or empty defaults to "/".
  const char* initial_route;

  // Number of elements in dart_entrypoint_argv.
  int dart_entrypoint_argc;

  // Arguments passed to the Dart entrypoint. The strings are copied during the
  // call to FlutterDesktopEngineSpawn.
  const char** dart_entrypoint_argv;
} FlutterDesktopSpawnConfig;

// ========== Engine ==========

// Creates a Flutter engine with the given properties.
FLUTTER_EXPORT FlutterDesktopEngineRef FlutterDesktopEngineCreate(
    const FlutterDesktopEngineProperties& engine_properties);

// Runs an instance of a Flutter engine with the given properties.
//
// If view is not specified, the engine is run in headless mode.
FLUTTER_EXPORT bool FlutterDesktopEngineRun(
    const FlutterDesktopEngineRef engine);

// Spawns an engine from a running parent engine.
//
// The parent must use kRunOnSeparateThread and must remain alive until all
// engines spawned from it have been shut down. The returned engine is already
// running: FlutterDesktopEngineRun must not be called on it. Shut it down with
// FlutterDesktopEngineShutdown before shutting down the parent.
//
// This function does not create a window or a view. All calls for a given
// parent must be made on the thread that ran that parent.
//
// Returns null on failure.
FLUTTER_EXPORT FlutterDesktopEngineRef
FlutterDesktopEngineSpawn(FlutterDesktopEngineRef parent,
                          const FlutterDesktopSpawnConfig& config);

// Spawns a previously created, not-yet-running engine from a running parent.
//
// Unlike FlutterDesktopEngineSpawn, this allows a view to be attached to the
// child before spawning, so rendering callbacks have a valid renderer during
// engine initialization. The child must have been created with
// FlutterDesktopEngineCreate. Ownership of the child remains with the caller.
// On success the child is already running and must be shut down before its
// parent. On failure the child remains unstarted and owned by the caller.
FLUTTER_EXPORT bool FlutterDesktopEngineSpawnInto(
    FlutterDesktopEngineRef parent,
    FlutterDesktopEngineRef child,
    const FlutterDesktopSpawnConfig& config);

// Shuts down the given engine instance.
//
// |engine| is no longer valid after this call.
FLUTTER_EXPORT void FlutterDesktopEngineShutdown(
    FlutterDesktopEngineRef engine);

// Returns the plugin registrar handle for the plugin with the given name.
//
// The name must be unique across the application.
FLUTTER_EXPORT FlutterDesktopPluginRegistrarRef
FlutterDesktopEngineGetPluginRegistrar(FlutterDesktopEngineRef engine,
                                       const char* plugin_name);

// Returns the messenger associated with the engine.
FLUTTER_EXPORT FlutterDesktopMessengerRef
FlutterDesktopEngineGetMessenger(FlutterDesktopEngineRef engine);

// Posts an app control to the engine instance.
FLUTTER_EXPORT void FlutterDesktopEngineNotifyAppControl(
    FlutterDesktopEngineRef engine,
    void* app_control);

// Posts a locale change notification to the engine instance.
FLUTTER_EXPORT void FlutterDesktopEngineNotifyLocaleChange(
    FlutterDesktopEngineRef engine);

// Posts a low memory notification to the engine instance.
FLUTTER_EXPORT void FlutterDesktopEngineNotifyLowMemoryWarning(
    FlutterDesktopEngineRef engine);

// Notifies the engine that the app is in an inactive state and not receiving
// user input.
FLUTTER_EXPORT void FlutterDesktopEngineNotifyAppIsInactive(
    FlutterDesktopEngineRef engine);

// Notifies the engine that the app is visible and responding to user input.
FLUTTER_EXPORT void FlutterDesktopEngineNotifyAppIsResumed(
    FlutterDesktopEngineRef engine);

// Notifies the engine that the app is not currently visible to the user, not
// responding to user input, and running in the background.
FLUTTER_EXPORT void FlutterDesktopEngineNotifyAppIsPaused(
    FlutterDesktopEngineRef engine);

// Notifies the engine that the engine is detached from any host views.
FLUTTER_EXPORT void FlutterDesktopEngineNotifyAppIsDetached(
    FlutterDesktopEngineRef engine);

// ========== View ==========

// Creates a view that hosts and displays the given engine instance.
FLUTTER_EXPORT FlutterDesktopViewRef FlutterDesktopViewCreateFromNewWindow(
    const FlutterDesktopWindowProperties& window_properties,
    FlutterDesktopEngineRef engine);

// Creates a Flutter view without taking ownership of |engine|.
//
// This is intended for engines managed by an engine group. The caller must
// destroy the view before shutting down or destroying the engine. Destroying
// this view detaches its renderer but leaves the engine running.
FLUTTER_EXPORT FlutterDesktopViewRef
FlutterDesktopViewCreateFromNewWindowNonOwning(
    const FlutterDesktopWindowProperties& window_properties,
    FlutterDesktopEngineRef engine);

// Destroys the view.
//
// The engine owned by the view will also be shut down implicitly.
// @warning This API is a work-in-progress and may change.
FLUTTER_EXPORT void FlutterDesktopViewDestroy(FlutterDesktopViewRef view);

// Returns a native UI toolkit handle for manipulation in host application.
//
// Cast the returned void*:
// - default (ecore_wl2) : to Ecore_Wl2_Window*
// - --use-tcore build   : to tizen_core_wl_window_h
// @warning This API is a work-in-progress and may change.
FLUTTER_EXPORT void* FlutterDesktopViewGetNativeHandle(
    FlutterDesktopViewRef view);

// Returns the resource id of current window.
FLUTTER_EXPORT uint32_t
FlutterDesktopViewGetResourceId(FlutterDesktopViewRef view);

// ========== Plugin Registrar (extensions) ==========

// Returns the view associated with this registrar's engine instance.
FLUTTER_EXPORT FlutterDesktopViewRef FlutterDesktopPluginRegistrarGetView(
    FlutterDesktopPluginRegistrarRef registrar);

#if defined(__cplusplus)
}  // extern "C"
#endif

#endif  // FLUTTER_SHELL_PLATFORM_TIZEN_PUBLIC_FLUTTER_TIZEN_H_
