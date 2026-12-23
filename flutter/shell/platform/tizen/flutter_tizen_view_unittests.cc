// Copyright 2026 Samsung Electronics Co., Ltd. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "flutter/shell/platform/tizen/flutter_tizen_view.h"

#include <atk/atk.h>

#include <cstdlib>
#include <string>
#include <vector>

#include "flutter/shell/platform/embedder/test_utils/proc_table_replacement.h"
#include "flutter/shell/platform/tizen/flutter_platform_node_delegate_tizen.h"
#include "flutter/shell/platform/tizen/testing/engine_modifier.h"
#include "flutter/shell/platform/tizen/tizen_window.h"
#include "gtest/gtest.h"

namespace flutter {
namespace testing {
namespace {

class TestTizenView : public TizenWindow {
 public:
  TestTizenView() : TizenWindow({}, false, true, false) {
    input_method_context_ = std::make_unique<TizenInputMethodContext>(0);
  }

  void* GetRenderTarget() override { return nullptr; }
  void* GetNativeHandle() override { return nullptr; }
  uintptr_t GetWindowId() override { return 0; }
  TizenGeometry GetGeometry() override { return geometry; }
  bool SetGeometry(TizenGeometry new_geometry) override {
    geometry = new_geometry;
    return true;
  }
  int32_t GetDpi() override { return 160; }
  uint32_t GetResourceId() override { return resource_id; }
  void UpdateFlutterCursor(const std::string& kind) override {}
  void Show() override {}
  int32_t GetRotation() override { return 0; }
  void SetPreferredOrientations(const std::vector<int>& rotations) override {}
  void* GetRenderTargetDisplay() override { return nullptr; }
  TizenGeometry GetScreenGeometry() override { return GetGeometry(); }
  void BindKeys(const std::vector<std::string>& keys) override {}
  void ActivateWindow() override { activated = true; }
  void RaiseWindow() override {}
  void LowerWindow() override {}

  void SetFocusable(bool focusable) { focusable_ = focusable; }

  bool activated = false;
  uint32_t resource_id = 0;
  TizenGeometry geometry = {0, 0, 100, 100};
};

TEST(FlutterTizenViewTest, SendsAndRequestsViewFocus) {
  {
    FlutterDesktopEngineProperties properties = {};
    properties.assets_path = "/foo/flutter_assets";
    properties.icu_data_path = "/foo/icudtl.dat";
    properties.aot_library_path = "/foo/libapp.so";

    FlutterProjectBundle project(properties);
    auto engine = std::make_unique<FlutterTizenEngine>(project);
    std::vector<FlutterViewFocusEvent> sent_events;
    EngineModifier modifier(engine.get());
    modifier.SetEngine(reinterpret_cast<FLUTTER_API_SYMBOL(FlutterEngine)>(1));
    modifier.embedder_api().SendViewFocusEvent = MOCK_ENGINE_PROC(
        SendViewFocusEvent,
        ([&sent_events](auto engine, const FlutterViewFocusEvent* event) {
          sent_events.push_back(*event);
          return kSuccess;
        }));
    modifier.embedder_api().Shutdown = [](auto engine) { return kSuccess; };

    auto tizen_view = std::make_unique<TestTizenView>();
    TestTizenView* tizen_view_ptr = tizen_view.get();
    FlutterTizenView view(kImplicitViewId, std::move(tizen_view),
                          std::move(engine), kEVulkan);

    view.OnFocus(kFocused);
    view.OnFocus(kFocused);
    ASSERT_EQ(sent_events.size(), 1u);
    EXPECT_EQ(sent_events[0].struct_size, sizeof(FlutterViewFocusEvent));
    EXPECT_EQ(sent_events[0].view_id, kImplicitViewId);
    EXPECT_EQ(sent_events[0].state, kFocused);
    EXPECT_EQ(sent_events[0].direction, kUndefined);

    view.OnFocus(kUnfocused);
    view.OnFocus(kUnfocused);
    ASSERT_EQ(sent_events.size(), 2u);
    EXPECT_EQ(sent_events[1].state, kUnfocused);

    FlutterViewFocusChangeRequest request = {
        .struct_size = sizeof(FlutterViewFocusChangeRequest),
        .view_id = kImplicitViewId,
        .state = kUnfocused,
        .direction = kUndefined,
    };
    view.OnFocusChangeRequest(request);
    EXPECT_FALSE(tizen_view_ptr->activated);

    request.state = kFocused;
    request.view_id = kImplicitViewId + 1;
    view.OnFocusChangeRequest(request);
    EXPECT_FALSE(tizen_view_ptr->activated);

    request.view_id = kImplicitViewId;
    view.OnFocusChangeRequest(request);
    EXPECT_TRUE(tizen_view_ptr->activated);

    tizen_view_ptr->activated = false;
    tizen_view_ptr->SetFocusable(false);
    view.OnFocus(kFocused);
    EXPECT_EQ(sent_events.size(), 2u);
    view.OnFocusChangeRequest(request);
    EXPECT_FALSE(tizen_view_ptr->activated);
  }
}

std::string FindAtkAttribute(AtkAttributeSet* attributes, const char* name) {
  std::string result;
  for (GSList* item = attributes; item != nullptr; item = item->next) {
    auto* attr = static_cast<AtkAttribute*>(item->data);
    if (attr && attr->name && attr->value &&
        std::string(attr->name) == std::string(name)) {
      result = attr->value;
      break;
    }
  }
  if (attributes) {
    atk_attribute_set_free(attributes);
  }
  return result;
}

TEST(FlutterTizenViewTest, ExposesWindowResourceIdInAccessibilityAttributes) {
  setenv("NO_AT_BRIDGE", "1", 0);

  FlutterDesktopEngineProperties properties = {};
  properties.assets_path = "/foo/flutter_assets";
  properties.icu_data_path = "/foo/icudtl.dat";
  properties.aot_library_path = "/foo/libapp.so";

  FlutterProjectBundle project(properties);
  auto engine = std::make_unique<FlutterTizenEngine>(project);
  FlutterTizenEngine* engine_ptr = engine.get();

  EngineModifier modifier(engine_ptr);
  modifier.SetEngine(reinterpret_cast<FLUTTER_API_SYMBOL(FlutterEngine)>(1));
  modifier.embedder_api().UpdateSemanticsEnabled =
      MOCK_ENGINE_PROC(UpdateSemanticsEnabled,
                       ([](auto engine, bool enabled) { return kSuccess; }));
  modifier.embedder_api().Shutdown = [](auto engine) { return kSuccess; };

  auto tizen_view = std::make_unique<TestTizenView>();
  tizen_view->geometry = {10, 20, 1280, 720};
  TestTizenView* tizen_view_ptr = tizen_view.get();

  {
    FlutterTizenView view(kImplicitViewId, std::move(tizen_view),
                          std::move(engine), kEVulkan);

    engine_ptr->SetSemanticsEnabled(true);
    auto window =
        FlutterPlatformAppDelegateTizen::GetInstance().GetWindow().lock();
    ASSERT_NE(window, nullptr);
    AtkObject* window_atk = ATK_OBJECT(window->GetNativeViewAccessible());
    ASSERT_NE(window_atk, nullptr);

    // Before the Wayland surface assigns a non-zero resource ID, "resID" is
    // omitted.
    EXPECT_EQ(FindAtkAttribute(atk_object_get_attributes(window_atk), "resID"),
              "");
    EXPECT_TRUE(window->GetBoundsRect(ui::AXCoordinateSystem::kScreenDIPs,
                                      ui::AXClippingBehavior::kUnclipped,
                                      nullptr) == gfx::Rect(10, 20, 1280, 720));

    // Constructing and destroying a second non-semantic FlutterTizenView (or a
    // headless engine) after the primary engine already owns the accessibility
    // window must not overwrite the bound view, geometry, or lazy "resID"
    // recovery.
    {
      auto headless_engine = std::make_unique<FlutterTizenEngine>(project);
      headless_engine->StopEngine();

      auto non_semantic_engine = std::make_unique<FlutterTizenEngine>(project);
      EngineModifier non_semantic_modifier(non_semantic_engine.get());
      non_semantic_modifier.SetEngine(
          reinterpret_cast<FLUTTER_API_SYMBOL(FlutterEngine)>(2));
      non_semantic_modifier.embedder_api().Shutdown = [](auto engine) {
        return kSuccess;
      };
      auto non_semantic_tizen_view = std::make_unique<TestTizenView>();
      non_semantic_tizen_view->geometry = {0, 0, 300, 200};
      non_semantic_tizen_view->resource_id = 99;
      FlutterTizenView non_semantic_view(
          kImplicitViewId, std::move(non_semantic_tizen_view),
          std::move(non_semantic_engine), kEVulkan);

      EXPECT_EQ(
          FindAtkAttribute(atk_object_get_attributes(window_atk), "resID"), "");
      EXPECT_TRUE(window->GetBoundsRect(ui::AXCoordinateSystem::kScreenDIPs,
                                        ui::AXClippingBehavior::kUnclipped,
                                        nullptr) ==
                  gfx::Rect(10, 20, 1280, 720));
    }

    // Once the native window resource ID becomes available, querying ATK
    // attributes lazily resolves and exposes "resID" for screen-reader window
    // matching.
    tizen_view_ptr->resource_id = 7;
    EXPECT_EQ(FindAtkAttribute(atk_object_get_attributes(window_atk), "resID"),
              "7");

    // Creating another view (even if it enables semantics before publishing a
    // semantics tree) and destroying it must preserve the active owner's
    // geometry and "resID".
    {
      auto other_engine = std::make_unique<FlutterTizenEngine>(project);
      FlutterTizenEngine* other_engine_ptr = other_engine.get();
      EngineModifier other_modifier(other_engine_ptr);
      other_modifier.SetEngine(
          reinterpret_cast<FLUTTER_API_SYMBOL(FlutterEngine)>(3));
      other_modifier.embedder_api().UpdateSemanticsEnabled = MOCK_ENGINE_PROC(
          UpdateSemanticsEnabled,
          ([](auto engine, bool enabled) { return kSuccess; }));
      other_modifier.embedder_api().Shutdown = [](auto engine) {
        return kSuccess;
      };
      auto other_tizen_view = std::make_unique<TestTizenView>();
      other_tizen_view->geometry = {5, 5, 400, 300};
      other_tizen_view->resource_id = 88;
      FlutterTizenView other_view(kImplicitViewId, std::move(other_tizen_view),
                                  std::move(other_engine), kEVulkan);
      other_engine_ptr->SetSemanticsEnabled(true);

      EXPECT_EQ(
          FindAtkAttribute(atk_object_get_attributes(window_atk), "resID"),
          "7");
      EXPECT_TRUE(window->GetBoundsRect(ui::AXCoordinateSystem::kScreenDIPs,
                                        ui::AXClippingBehavior::kUnclipped,
                                        nullptr) ==
                  gfx::Rect(10, 20, 1280, 720));
    }
    EXPECT_EQ(FindAtkAttribute(atk_object_get_attributes(window_atk), "resID"),
              "7");
  }

  // After FlutterTizenView teardown, the window delegate detaches its view
  // pointer cleanly.
  auto window =
      FlutterPlatformAppDelegateTizen::GetInstance().GetWindow().lock();
  ASSERT_NE(window, nullptr);
  AtkObject* window_atk = ATK_OBJECT(window->GetNativeViewAccessible());
  EXPECT_EQ(FindAtkAttribute(atk_object_get_attributes(window_atk), "resID"),
            "");

  FlutterPlatformAppDelegateTizen::GetInstance().SetAccessibilityStatus(false);
}

}  // namespace
}  // namespace testing
}  // namespace flutter
