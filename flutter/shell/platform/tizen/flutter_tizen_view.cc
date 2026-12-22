// Copyright 2022 Samsung Electronics Co., Ltd. All rights reserved.
// Copyright 2013 The Flutter Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "flutter_tizen_view.h"

#include <algorithm>

#include "flutter/shell/platform/tizen/logger.h"
#include "flutter/shell/platform/tizen/system_utils.h"
#include "flutter/shell/platform/tizen/tizen_renderer_egl.h"
#include "flutter/shell/platform/tizen/tizen_window.h"

namespace {

constexpr char kSysMenuKey[] = "XF86SysMenu";
constexpr char kBackKey[] = "XF86Back";
constexpr char kExitKey[] = "XF86Exit";

// Keys that should always be handled by the app first but not by the system.
const std::vector<std::string> kBindableSystemKeys = {
    "XF86Menu",           "XF86Back",         "XF86AudioPlay",
    "XF86AudioPause",     "XF86AudioStop",    "XF86AudioNext",
    "XF86AudioPrev",      "XF86AudioRewind",  "XF86AudioForward",
    "XF86AudioPlayPause", "XF86AudioRecord",  "XF86LowerChannel",
    "XF86RaiseChannel",   "XF86ChannelList",  "XF86PreviousChannel",
    "XF86SimpleMenu",     "XF86History",      "XF86Favorites",
    "XF86Info",           "XF86Red",          "XF86Green",
    "XF86Yellow",         "XF86Blue",         "XF86Subtitle",
    "XF86PlayBack",       "XF86ChannelGuide", "XF86Caption",
    "XF86Exit",
};

// The multiplier is taken from the Chromium source
// (ui/events/x/events_x_utils.cc).
constexpr int32_t kScrollOffsetMultiplier = 53;

}  // namespace

namespace flutter {

FlutterTizenView::FlutterTizenView(FlutterViewId view_id,
                                   std::unique_ptr<TizenViewBase> tizen_view,
                                   std::unique_ptr<FlutterTizenEngine> engine,
                                   FlutterDesktopRendererType renderer_type,
                                   double user_pixel_ratio)
    : view_id_(view_id),
      tizen_view_(std::move(tizen_view)),
      owned_engine_(std::move(engine)),
      engine_(owned_engine_.get()),
      user_pixel_ratio_(user_pixel_ratio) {
  tizen_view_->SetView(this);
  engine_->SetView(this, renderer_type);
  SetupChannels();

  if (auto* window = dynamic_cast<TizenWindow*>(tizen_view_.get())) {
    window->BindKeys(kBindableSystemKeys);
  }
}

FlutterTizenView::FlutterTizenView(FlutterViewId view_id,
                                   std::unique_ptr<TizenViewBase> tizen_view,
                                   FlutterTizenEngine* engine,
                                   FlutterDesktopRendererType renderer_type,
                                   double user_pixel_ratio)
    : view_id_(view_id),
      tizen_view_(std::move(tizen_view)),
      engine_(engine),
      user_pixel_ratio_(user_pixel_ratio) {
  tizen_view_->SetView(this);
  engine_->SetView(this, renderer_type);
  SetupChannels();

  if (auto* window = dynamic_cast<TizenWindow*>(tizen_view_.get())) {
    window->BindKeys(kBindableSystemKeys);
  }
}

FlutterTizenView::~FlutterTizenView() {
  if (engine_) {
    if (platform_view_channel_) {
      platform_view_channel_->Dispose();
    }
    // Stop rendering before destroying the native window. A non-owning view
    // does not delete the engine handle, but it still stops the engine.
    engine_->StopEngine();
  }
}

void FlutterTizenView::OnEngineStopped() {
  // Channel destructors unregister callbacks through the engine's messenger.
  // Release them while the engine and its dispatcher are still alive.
  if (platform_view_channel_) {
    platform_view_channel_->Dispose();
  }
  input_panel_channel_.reset();
  input_device_channel_.reset();
  text_input_channel_.reset();
  mouse_cursor_channel_.reset();
  platform_view_channel_.reset();
  platform_channel_.reset();
  window_channel_.reset();
  internal_plugin_registrar_.reset();
  engine_ = nullptr;
}

void FlutterTizenView::SetupChannels() {
  internal_plugin_registrar_ =
      std::make_unique<PluginRegistrar>(engine_->plugin_registrar());

  BinaryMessenger* messenger = internal_plugin_registrar_->messenger();

  auto* window = dynamic_cast<TizenWindow*>(tizen_view_.get());
  window_channel_ = std::make_unique<WindowChannel>(messenger, window);

  platform_channel_ =
      std::make_unique<PlatformChannel>(messenger, tizen_view_.get());

  double pixel_ratio;
  if (user_pixel_ratio_ == 0.0) {
    pixel_ratio = ComputePixelRatio(tizen_view_->GetDpi());
  } else {
    pixel_ratio = user_pixel_ratio_;
  }
  platform_view_channel_ =
      std::make_unique<PlatformViewChannel>(messenger, pixel_ratio);
  mouse_cursor_channel_ =
      std::make_unique<MouseCursorChannel>(messenger, tizen_view_.get());
  text_input_channel_ = std::make_unique<TextInputChannel>(
      internal_plugin_registrar_->messenger(),
      tizen_view_->input_method_context());

  input_device_channel_ = std::make_unique<InputDeviceChannel>(messenger);
  input_panel_channel_ = std::make_unique<InputPanelChannel>(
      messenger, tizen_view_->input_method_context());
  tizen_view_->input_method_context()->SetOnInputPanelGeometryChanged(
      [this](const InputPanelGeometry& geometry) {
        OnInputPanelGeometryChanged(geometry);
      });
}

void FlutterTizenView::OnResize(int32_t left,
                                int32_t top,
                                int32_t width,
                                int32_t height) {
  if (rotation_degree_ == 90 || rotation_degree_ == 270) {
    std::swap(width, height);
  }

  engine_->renderer()->ResizeSurface(width, height);

  SendWindowMetrics(left, top, width, height, 0.0);
}

void FlutterTizenView::OnRotate(int32_t degree) {
  TizenGeometry geometry = tizen_view_->GetGeometry();
  int32_t width = geometry.width;
  int32_t height = geometry.height;
  if (dynamic_cast<TizenRendererEgl*>(engine_->renderer())) {
    rotation_degree_ = (degree % 360 + 360) % 360;
    const double w = width;
    const double h = height;
    switch (rotation_degree_) {
      case 0:
        flutter_transformation_ = {1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0};
        break;
      case 90:
        flutter_transformation_ = {0.0, 1.0, 0.0, -1.0, 0.0, h, 0.0, 0.0, 1.0};
        break;
      case 180:
        flutter_transformation_ = {-1.0, 0.0, w, 0.0, -1.0, h, 0.0, 0.0, 1.0};
        break;
      case 270:
        flutter_transformation_ = {0.0, -1.0, w, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0};
        break;
      default: {
        double rad = (360 - rotation_degree_) * M_PI / 180;
        flutter_transformation_ = {
            cos(rad), -sin(rad), 0.0, sin(rad), cos(rad), 0.0, 0.0, 0.0, 1.0,
        };
        break;
      }
    }

    if (rotation_degree_ == 90 || rotation_degree_ == 270) {
      std::swap(width, height);
    }
  }

  engine_->renderer()->ResizeSurface(width, height);

  // Window position does not change on rotation regardless of its
  // orientation.
  SendWindowMetrics(geometry.left, geometry.top, width, height, 0.0);
}

void FlutterTizenView::OnFocus(FlutterViewFocusState focus_state) {
  if (focus_state == kFocused) {
    auto* window = dynamic_cast<TizenWindow*>(tizen_view_.get());
    if (window && !window->focusable()) {
      return;
    }
  }
  if (focus_state == last_focus_state_) {
    return;
  }
  last_focus_state_ = focus_state;
  FlutterViewFocusEvent event = {};
  event.struct_size = sizeof(event);
  event.view_id = view_id_;
  event.state = focus_state;
  event.direction = FlutterViewFocusDirection::kUndefined;
  engine_->SendViewFocusEvent(event);
}

void FlutterTizenView::OnFocusChangeRequest(
    const FlutterViewFocusChangeRequest& request) {
  if (request.view_id != view_id_ || request.state != kFocused) {
    return;
  }
  if (auto* window = dynamic_cast<TizenWindow*>(tizen_view_.get())) {
    if (window->focusable()) {
      window->ActivateWindow();
    }
  }
}

FlutterTizenView::PointerState* FlutterTizenView::GetOrCreatePointerState(
    FlutterPointerDeviceKind device_kind,
    int32_t device_id) {
  // Create a virtual pointer ID that is unique across all device types
  // to prevent pointers from clashing in the engine's converter
  // (lib/ui/window/pointer_data_packet_converter.cc)
  int32_t pointer_id = (static_cast<int32_t>(device_kind) << 28) | device_id;

  auto [iter, added] = pointer_states_.try_emplace(pointer_id, nullptr);
  if (added) {
    auto state = std::make_unique<PointerState>();
    state->device_kind = device_kind;
    state->pointer_id = pointer_id;
    iter->second = std::move(state);
  }
  return iter->second.get();
}

FlutterPointerPhase FlutterTizenView::GetPointerPhaseFromState(
    const PointerState* state) const {
  // For details about this logic, see FlutterPointerPhase in the embedder.h
  // file.
  if (state->buttons == 0) {
    return state->flutter_state_is_down ? FlutterPointerPhase::kUp
                                        : FlutterPointerPhase::kHover;
  } else {
    return state->flutter_state_is_down ? FlutterPointerPhase::kMove
                                        : FlutterPointerPhase::kDown;
  }
}

void FlutterTizenView::OnPointerMove(double x,
                                     double y,
                                     size_t timestamp,
                                     FlutterPointerDeviceKind device_kind,
                                     int32_t device_id) {
  PointerState* state = GetOrCreatePointerState(device_kind, device_id);
  FlutterPointerPhase phase = GetPointerPhaseFromState(state);
  SendFlutterPointerEvent(phase, x, y, 0, 0, timestamp, state);
}

void FlutterTizenView::OnPointerDown(double x,
                                     double y,
                                     FlutterPointerMouseButtons button,
                                     size_t timestamp,
                                     FlutterPointerDeviceKind device_kind,
                                     int32_t device_id) {
  if (button != 0) {
    PointerState* state = GetOrCreatePointerState(device_kind, device_id);
    state->buttons |= button;
    FlutterPointerPhase phase = GetPointerPhaseFromState(state);
    SendFlutterPointerEvent(phase, x, y, 0, 0, timestamp, state);

    state->flutter_state_is_down = true;
  }
}

void FlutterTizenView::OnPointerUp(double x,
                                   double y,
                                   FlutterPointerMouseButtons button,
                                   size_t timestamp,
                                   FlutterPointerDeviceKind device_kind,
                                   int32_t device_id) {
  if (button != 0) {
    PointerState* state = GetOrCreatePointerState(device_kind, device_id);
    state->buttons &= ~button;
    FlutterPointerPhase phase = GetPointerPhaseFromState(state);
    SendFlutterPointerEvent(phase, x, y, 0, 0, timestamp, state);

    if (phase == FlutterPointerPhase::kUp) {
      state->flutter_state_is_down = false;
    }
  }
}

void FlutterTizenView::OnScroll(double x,
                                double y,
                                double delta_x,
                                double delta_y,
                                size_t timestamp,
                                FlutterPointerDeviceKind device_kind,
                                int32_t device_id) {
  PointerState* state = GetOrCreatePointerState(device_kind, device_id);
  FlutterPointerPhase phase = GetPointerPhaseFromState(state);
  SendFlutterPointerEvent(phase, x, y, delta_x, delta_y, timestamp, state);
}

void FlutterTizenView::OnKey(const char* key,
                             const char* string,
                             const char* compose,
                             uint32_t modifiers,
                             uint32_t scan_code,
                             const char* device_name,
                             bool is_down) {
  if (is_down) {
    FT_LOG(Info) << "Key symbol: " << key << ", code: 0x" << std::setw(8)
                 << std::setfill('0') << std::right << std::hex << scan_code;
  }

  // Do not handle the TV system menu key.
  if (strcmp(key, kSysMenuKey) == 0) {
    return;
  }

  if (input_device_channel_ && is_down) {
    input_device_channel_->SetLastKeyboardInfo(
        device_name ? std::string(device_name) : std::string());
  }

  if (text_input_channel_) {
    if (text_input_channel_->SendKey(key, string, compose, modifiers, scan_code,
                                     is_down)) {
      return;
    }
  }

  if (platform_view_channel_) {
    if (platform_view_channel_->SendKey(key, string, compose, modifiers,
                                        scan_code, is_down)) {
      return;
    }
  }

  if (engine_->keyboard_channel()) {
    bool& backkey_handled = backkey_handled_;
    engine_->keyboard_channel()->SendKey(
        key, string, compose, modifiers, scan_code, is_down,
        [engine = engine_, symbol = std::string(key), is_down,
         &backkey_handled](bool handled) {
          // If System's back key is handled in key-down, it should be
          // handled so that "popRoute" is not called in key-up.
          if (symbol == kBackKey) {
            if (is_down) {
              backkey_handled = handled;
            } else {
              handled |= backkey_handled;
              backkey_handled = false;
            }
          }
          if (handled) {
            return;
          }
          if (symbol == kBackKey && !is_down) {
            if (engine->navigation_channel()) {
              engine->navigation_channel()->PopRoute();
            }
          } else if (symbol == kExitKey && !is_down) {
            ui_app_exit();
          }
        });
  }
}

void FlutterTizenView::OnComposeBegin() {
  text_input_channel_->OnComposeBegin();
}

void FlutterTizenView::OnComposeChange(const std::string& str, int cursor_pos) {
  text_input_channel_->OnComposeChange(str, cursor_pos);
}

void FlutterTizenView::OnComposeEnd() {
  text_input_channel_->OnComposeEnd();
}

void FlutterTizenView::OnCommit(const std::string& str) {
  text_input_channel_->OnCommit(str);
}

void FlutterTizenView::SendInitialGeometry() {
  if (auto* window = dynamic_cast<TizenWindow*>(tizen_view_.get())) {
    OnRotate(window->GetRotation());
  } else {
    TizenGeometry geometry = tizen_view_->GetGeometry();
    SendWindowMetrics(geometry.left, geometry.top, geometry.width,
                      geometry.height, 0.0);
  }
}

void FlutterTizenView::OnInputPanelGeometryChanged(
    const InputPanelGeometry& panel) {
  input_panel_geometry_ = panel;
  if (!engine_->IsRunning()) {
    return;
  }
  TizenGeometry geometry = tizen_view_->GetGeometry();
  if (rotation_degree_ == 90 || rotation_degree_ == 270) {
    std::swap(geometry.width, geometry.height);
  }
  SendWindowMetrics(geometry.left, geometry.top, geometry.width,
                    geometry.height, 0.0);
}

void FlutterTizenView::SendWindowMetrics(int32_t left,
                                         int32_t top,
                                         int32_t width,
                                         int32_t height,
                                         double pixel_ratio) {
  if (pixel_ratio == 0.0) {
    if (user_pixel_ratio_ == 0.0) {
      pixel_ratio = ComputePixelRatio(tizen_view_->GetDpi());
    } else {
      pixel_ratio = user_pixel_ratio_;
    }
  }

  const auto& panel = input_panel_geometry_;
  const double x = static_cast<double>(panel.x) - left;
  const double y = static_cast<double>(panel.y) - top;
  const double right = x + panel.w;
  const double bottom = y + panel.h;
  double inset_top = 0.0;
  double inset_right = 0.0;
  double inset_bottom = 0.0;
  double inset_left = 0.0;
  if (panel.w > 0 && panel.h > 0 && width > 0 && height > 0) {
    if (x <= 0 && right >= width) {
      if (y < height && bottom >= height) {
        inset_bottom = height - std::max(0.0, y);
      } else if (y <= 0 && bottom > 0) {
        inset_top = std::min(bottom, static_cast<double>(height));
      }
    } else if (y <= 0 && bottom >= height) {
      if (x < width && right >= width) {
        inset_right = width - std::max(0.0, x);
      } else if (x <= 0 && right > 0) {
        inset_left = std::min(right, static_cast<double>(width));
      }
    }
  }
  engine_->SendWindowMetrics(left, top, width, height, pixel_ratio, inset_top,
                             inset_right, inset_bottom, inset_left);
}

void FlutterTizenView::SendFlutterPointerEvent(FlutterPointerPhase phase,
                                               double x,
                                               double y,
                                               double delta_x,
                                               double delta_y,
                                               size_t timestamp,
                                               PointerState* state) {
  TizenGeometry geometry = tizen_view_->GetGeometry();
  double new_x = x, new_y = y;

  if (rotation_degree_ == 90) {
    new_x = geometry.height - y;
    new_y = x;
  } else if (rotation_degree_ == 180) {
    new_x = geometry.width - x;
    new_y = geometry.height - y;
  } else if (rotation_degree_ == 270) {
    new_x = y;
    new_y = geometry.width - x;
  }

  // If the pointer isn't already added, synthesize an add to satisfy
  // Flutter's expectations about events.
  if (!state->flutter_state_is_added) {
    FlutterPointerEvent event = {};
    event.struct_size = sizeof(event);
    event.phase = FlutterPointerPhase::kAdd;
    event.x = new_x;
    event.y = new_y;
    event.timestamp = timestamp * 1000;
    event.device = state->pointer_id;
    event.device_kind = state->device_kind;
    event.buttons = state->buttons;
    event.view_id = view_id();
    engine_->SendPointerEvent(event);

    state->flutter_state_is_added = true;
  }

  FlutterPointerEvent event = {};
  event.struct_size = sizeof(event);
  event.phase = phase;
  event.x = new_x;
  event.y = new_y;
  if (delta_x != 0 || delta_y != 0) {
    event.signal_kind = kFlutterPointerSignalKindScroll;
  }
  event.scroll_delta_x = delta_x * kScrollOffsetMultiplier;
  event.scroll_delta_y = delta_y * kScrollOffsetMultiplier;
  event.timestamp = timestamp * 1000;
  event.device = state->pointer_id;
  event.device_kind = state->device_kind;
  event.buttons = state->buttons;
  event.view_id = view_id();
  engine_->SendPointerEvent(event);
}

}  // namespace flutter
