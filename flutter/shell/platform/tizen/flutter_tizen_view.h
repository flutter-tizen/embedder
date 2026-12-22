// Copyright 2022 Samsung Electronics Co., Ltd. All rights reserved.
// Copyright 2013 The Flutter Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef EMBEDDER_FLUTTER_TIZEN_VIEW_H_
#define EMBEDDER_FLUTTER_TIZEN_VIEW_H_

#include <cstdint>
#include <memory>
#include <string>

#include "flutter/shell/platform/common/client_wrapper/include/flutter/plugin_registrar.h"
#include "flutter/shell/platform/embedder/embedder.h"
#include "flutter/shell/platform/tizen/channels/input_device_channel.h"
#include "flutter/shell/platform/tizen/channels/input_panel_channel.h"
#include "flutter/shell/platform/tizen/channels/mouse_cursor_channel.h"
#include "flutter/shell/platform/tizen/channels/platform_channel.h"
#include "flutter/shell/platform/tizen/channels/text_input_channel.h"
#include "flutter/shell/platform/tizen/channels/window_channel.h"
#include "flutter/shell/platform/tizen/flutter_tizen_engine.h"
#include "flutter/shell/platform/tizen/tizen_view_base.h"
#include "flutter/shell/platform/tizen/tizen_view_event_handler_delegate.h"

namespace flutter {

class FlutterTizenView : public TizenViewEventHandlerDelegate {
 public:
  FlutterTizenView(FlutterViewId view_id,
                   std::unique_ptr<TizenViewBase> tizen_view,
                   std::unique_ptr<FlutterTizenEngine> engine,
                   FlutterDesktopRendererType renderer_type,
                   double user_pixel_ratio = 0);

  // Creates a view that does not own |engine|. If the engine is stopped first,
  // it detaches this view automatically.
  FlutterTizenView(FlutterViewId view_id,
                   std::unique_ptr<TizenViewBase> tizen_view,
                   FlutterTizenEngine* engine,
                   FlutterDesktopRendererType renderer_type,
                   double user_pixel_ratio = 0);

  virtual ~FlutterTizenView();

  // Get the view's unique identifier.
  FlutterViewId view_id() const { return view_id_; }

  // Set up window dependent channels.
  void SetupChannels();

  FlutterTizenEngine* engine() { return engine_; }

  // Clears the engine association when a non-owning engine is stopped first.
  void OnEngineStopped();

  TizenViewBase* tizen_view() { return tizen_view_.get(); }

  void OnResize(int32_t left,
                int32_t top,
                int32_t width,
                int32_t height) override;

  void OnRotate(int32_t degree) override;

  void OnFocus(FlutterViewFocusState focus_state);

  void OnFocusChangeRequest(const FlutterViewFocusChangeRequest& request);

  void OnPointerMove(double x,
                     double y,
                     size_t timestamp,
                     FlutterPointerDeviceKind device_kind,
                     int32_t device_id) override;

  void OnPointerDown(double x,
                     double y,
                     FlutterPointerMouseButtons button,
                     size_t timestamp,
                     FlutterPointerDeviceKind device_kind,
                     int32_t device_id) override;

  void OnPointerUp(double x,
                   double y,
                   FlutterPointerMouseButtons button,
                   size_t timestamp,
                   FlutterPointerDeviceKind device_kind,
                   int32_t device_id) override;

  void OnScroll(double x,
                double y,
                double delta_x,
                double delta_y,
                size_t timestamp,
                FlutterPointerDeviceKind device_kind,
                int32_t device_id) override;

  void OnKey(const char* key,
             const char* string,
             const char* compose,
             uint32_t modifiers,
             uint32_t scan_code,
             const char* device_name,
             bool is_down) override;

  void OnComposeBegin() override;

  void OnComposeChange(const std::string& str, int cursor_pos) override;

  void OnComposeEnd() override;

  void OnCommit(const std::string& str) override;

  FlutterTransformation GetFlutterTransformation() {
    return flutter_transformation_;
  }

  void SendInitialGeometry();

  void OnInputPanelGeometryChanged(const InputPanelGeometry& geometry);

  PlatformViewChannel* platform_view_channel() {
    return platform_view_channel_.get();
  }

  TextInputChannel* text_input_channel() { return text_input_channel_.get(); }

 private:
  // Struct holding the state of an individual pointer. The engine doesn't keep
  // track of which buttons have been pressed, so it's the embedder's
  // responsibility.
  struct PointerState {
    // The device kind.
    FlutterPointerDeviceKind device_kind = kFlutterPointerDeviceKindTouch;

    // A virtual pointer ID that is unique across all device kinds.
    int32_t pointer_id = 0;

    // True if the last event sent to Flutter had at least one button pressed.
    bool flutter_state_is_down = false;

    // True if kAdd has been sent to Flutter. Used to determine whether
    // to send a kAdd event before sending an incoming pointer event, since
    // Flutter expects pointers to be added before events are sent for them.
    bool flutter_state_is_added = false;

    // The currently pressed buttons, as represented in FlutterPointerEvent.
    uint64_t buttons = 0;
  };

  // Creates a PointerState object unless it already exists.
  PointerState* GetOrCreatePointerState(FlutterPointerDeviceKind device_kind,
                                        int32_t device_id);

  // Returns a FlutterPointerPhase corresponding to the current pointer state.
  FlutterPointerPhase GetPointerPhaseFromState(const PointerState* state) const;

  // Sends a window metrics update to the Flutter engine using current window
  // dimensions in physical.
  void SendWindowMetrics(int32_t left,
                         int32_t top,
                         int32_t width,
                         int32_t height,
                         double pixel_ratio);

  // Reports pointer event to Flutter engine.
  void SendFlutterPointerEvent(FlutterPointerPhase phase,
                               double x,
                               double y,
                               double delta_x,
                               double delta_y,
                               size_t timestamp,
                               PointerState* state);

  // The view's unique identifier.
  FlutterViewId view_id_;

  // The platform view associated with this Flutter view.
  std::unique_ptr<TizenViewBase> tizen_view_;

  // The engine associated with this view. If non-null, |owned_engine_| owns
  // |engine_|. Otherwise, the caller is responsible for the engine lifetime.
  std::unique_ptr<FlutterTizenEngine> owned_engine_;
  FlutterTizenEngine* engine_;

  // Keeps track of pointer states.
  std::unordered_map<int32_t, std::unique_ptr<PointerState>> pointer_states_;

  // The focus state most recently sent to the engine. Views start out
  // unfocused. Used to avoid sending duplicate focus events when multiple
  // lifecycle transitions map to the same focus state.
  FlutterViewFocusState last_focus_state_ = kUnfocused;

  // The plugin registrar managing internal plugins.
  std::unique_ptr<PluginRegistrar> internal_plugin_registrar_;

  // A plugin that implements the Tizen window channel.
  std::unique_ptr<WindowChannel> window_channel_;

  // A plugin that implements the Flutter platform channel.
  std::unique_ptr<PlatformChannel> platform_channel_;

  // A plugin that implements the Flutter platform view channel.
  std::unique_ptr<PlatformViewChannel> platform_view_channel_;

  // A plugin that implements the Flutter cursor channel.
  std::unique_ptr<MouseCursorChannel> mouse_cursor_channel_;

  // A plugin that implements the Flutter textinput channel.
  std::unique_ptr<TextInputChannel> text_input_channel_;

  // A plugin to report input device information.
  std::unique_ptr<InputDeviceChannel> input_device_channel_;

  // A plugin to report input panel information.
  std::unique_ptr<InputPanelChannel> input_panel_channel_;

  InputPanelGeometry input_panel_geometry_;

  // The current view rotation degree.
  int32_t rotation_degree_ = 0;

  // The current view transformation.
  FlutterTransformation flutter_transformation_ = {1.0, 0.0, 0.0, 0.0, 1.0,
                                                   0.0, 0.0, 0.0, 1.0};
  // The user-defined pixel ratio.
  double user_pixel_ratio_ = 0;

  // Whether the back key of the system has been handled.
  bool backkey_handled_ = false;
};

}  // namespace flutter

#endif  // EMBEDDER_FLUTTER_TIZEN_VIEW_H_
