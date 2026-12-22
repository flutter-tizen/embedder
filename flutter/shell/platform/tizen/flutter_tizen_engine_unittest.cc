// Copyright 2021 Samsung Electronics Co., Ltd. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "flutter/shell/platform/tizen/flutter_tizen_engine.h"

#include "flutter/shell/platform/embedder/test_utils/proc_table_replacement.h"
#include "flutter/shell/platform/tizen/flutter_tizen_view.h"
#include "flutter/shell/platform/tizen/testing/engine_modifier.h"
#include "flutter/shell/platform/tizen/tizen_window.h"
#include "gtest/gtest.h"

namespace flutter {
namespace testing {
namespace {

using EngineHandle = FLUTTER_API_SYMBOL(FlutterEngine);

class TestTizenWindow : public TizenWindow {
 public:
  TestTizenWindow() : TizenWindow({}, false, true, false) {
    input_method_context_ = std::make_unique<TizenInputMethodContext>(0);
  }

  void* GetRenderTarget() override { return nullptr; }
  void* GetNativeHandle() override { return nullptr; }
  uintptr_t GetWindowId() override { return 0; }
  TizenGeometry GetGeometry() override { return {0, 0, 100, 100}; }
  bool SetGeometry(TizenGeometry geometry) override { return true; }
  int32_t GetDpi() override { return 160; }
  uint32_t GetResourceId() override { return 0; }
  void UpdateFlutterCursor(const std::string& kind) override {}
  void Show() override {}
  int32_t GetRotation() override { return 0; }
  void SetPreferredOrientations(const std::vector<int>& rotations) override {}
  void* GetRenderTargetDisplay() override { return nullptr; }
  TizenGeometry GetScreenGeometry() override { return GetGeometry(); }
  void BindKeys(const std::vector<std::string>& keys) override {}
  void ActivateWindow() override {}
  void RaiseWindow() override {}
  void LowerWindow() override {}
};

}  // namespace

class FlutterTizenEngineTest : public ::testing::Test {
 protected:
  void SetUp() {
    FlutterDesktopEngineProperties engine_prop = {};
    engine_prop.assets_path = "/foo/flutter_assets";
    engine_prop.icu_data_path = "/foo/icudtl.dat";
    engine_prop.aot_library_path = "/foo/libapp.so";
    engine_prop.ui_thread_policy =
        FlutterDesktopUIThreadPolicy::kRunOnPlatformThread;

    FlutterProjectBundle project(engine_prop);
    auto engine = std::make_unique<FlutterTizenEngine>(project);

    EngineModifier modifier(engine.get());
    // Force the non-AOT path unless overridden by the test.
    modifier.embedder_api().RunsAOTCompiledDartCode = []() { return false; };

    engine_ = engine.release();
  }

  void TearDown() {
    if (engine_) {
      delete engine_;
    }
    engine_ = nullptr;
  }

  FlutterTizenEngine* engine_ = nullptr;

  std::unique_ptr<FlutterTizenEngine> CreateEngine(
      FlutterDesktopUIThreadPolicy ui_thread_policy) {
    FlutterDesktopEngineProperties engine_prop = {};
    engine_prop.assets_path = "/foo/flutter_assets";
    engine_prop.icu_data_path = "/foo/icudtl.dat";
    engine_prop.aot_library_path = "/foo/libapp.so";
    engine_prop.ui_thread_policy = ui_thread_policy;

    FlutterProjectBundle project(engine_prop);
    auto engine = std::make_unique<FlutterTizenEngine>(project);
    EngineModifier modifier(engine.get());
    modifier.embedder_api().RunsAOTCompiledDartCode = []() { return false; };
    return engine;
  }

  void SetRunning(FlutterTizenEngine* engine) {
    EngineModifier modifier(engine);
    modifier.SetEngine(reinterpret_cast<FLUTTER_API_SYMBOL(FlutterEngine)>(1));
    modifier.embedder_api().Shutdown = [](auto engine) { return kSuccess; };
  }

  void StubPostStartCalls(FlutterTizenEngine* engine) {
    EngineModifier modifier(engine);
    modifier.embedder_api().Shutdown = [](auto engine) { return kSuccess; };
    modifier.embedder_api().NotifyDisplayUpdate = MOCK_ENGINE_PROC(
        NotifyDisplayUpdate,
        ([](auto engine, FlutterEngineDisplaysUpdateType update_type,
            const FlutterEngineDisplay* displays,
            size_t display_count) { return kSuccess; }));
    modifier.embedder_api().UpdateLocales = MOCK_ENGINE_PROC(
        UpdateLocales, ([](auto engine, const FlutterLocale** locales,
                           size_t locales_count) { return kSuccess; }));
    modifier.embedder_api().SendPlatformMessage =
        MOCK_ENGINE_PROC(SendPlatformMessage,
                         ([](auto engine, auto message) { return kSuccess; }));
  }
};

TEST_F(FlutterTizenEngineTest, RunDoesExpectedInitialization) {
  EngineModifier modifier(engine_);
  bool run_called = false;
  modifier.embedder_api().Run = MOCK_ENGINE_PROC(
      Run, ([&run_called, engine_instance = engine_](
                size_t version, const FlutterRendererConfig* config,
                const FlutterProjectArgs* args, void* user_data,
                FLUTTER_API_SYMBOL(FlutterEngine) * engine_out) {
        run_called = true;
        *engine_out = reinterpret_cast<FLUTTER_API_SYMBOL(FlutterEngine)>(1);

        EXPECT_EQ(version, (size_t)FLUTTER_ENGINE_VERSION);
        EXPECT_NE(config, nullptr);
        EXPECT_EQ(user_data, engine_instance);

        EXPECT_STREQ(args->assets_path, "/foo/flutter_assets");
        EXPECT_STREQ(args->icu_data_path, "/foo/icudtl.dat");
        EXPECT_EQ(args->dart_entrypoint_argc, 0);
        EXPECT_NE(args->platform_message_callback, nullptr);
        EXPECT_NE(args->view_focus_change_request_callback, nullptr);
        EXPECT_NE(args->custom_task_runners, nullptr);
        EXPECT_EQ(args->custom_task_runners->platform_task_runner,
                  args->custom_task_runners->ui_task_runner);
        EXPECT_EQ(args->custom_dart_entrypoint, nullptr);

        return kSuccess;
      }));

  bool notify_display_update_called = false;
  modifier.embedder_api().NotifyDisplayUpdate = MOCK_ENGINE_PROC(
      NotifyDisplayUpdate,
      ([&notify_display_update_called](
           auto engine, FlutterEngineDisplaysUpdateType update_type,
           const FlutterEngineDisplay* displays, size_t display_count) {
        notify_display_update_called = true;
        EXPECT_GE(display_count, (size_t)1);
        EXPECT_EQ(update_type, kFlutterEngineDisplaysUpdateTypeStartup);
        EXPECT_NE(displays, nullptr);

        return kSuccess;
      }));

  // It should send locale info.
  bool update_locales_called = false;
  modifier.embedder_api().UpdateLocales = MOCK_ENGINE_PROC(
      UpdateLocales,
      ([&update_locales_called](auto engine, const FlutterLocale** locales,
                                size_t locales_count) {
        update_locales_called = true;
        EXPECT_GT(locales_count, (size_t)0);
        EXPECT_NE(locales, nullptr);

        return kSuccess;
      }));

  // And it should send initial settings info.
  bool settings_message_sent = false;
  modifier.embedder_api().SendPlatformMessage = MOCK_ENGINE_PROC(
      SendPlatformMessage,
      ([&settings_message_sent](auto engine, auto message) {
        if (std::string(message->channel) == std::string("flutter/settings")) {
          settings_message_sent = true;
        }

        return kSuccess;
      }));

  engine_->RunEngine();

  EXPECT_TRUE(run_called);
  EXPECT_TRUE(notify_display_update_called);
  EXPECT_TRUE(update_locales_called);
  EXPECT_TRUE(settings_message_sent);
  EXPECT_NE(engine_->plugin_registrar(), nullptr);
  EXPECT_EQ(engine_->texture_registrar(), nullptr);
  EXPECT_FALSE(
      engine_->IsViewRendererCompatible(FlutterDesktopRendererType::kEGL));
  EXPECT_FALSE(
      engine_->IsViewRendererCompatible(FlutterDesktopRendererType::kEVulkan));

  modifier.embedder_api().Shutdown = [](auto engine) { return kSuccess; };
}

TEST_F(FlutterTizenEngineTest, NonOwningViewRejectsSecondAttachment) {
  EngineModifier modifier(engine_);
  auto run = [](size_t version, const FlutterRendererConfig* config,
                const FlutterProjectArgs* args, void* user_data,
                auto engine_out) {
    *engine_out = reinterpret_cast<EngineHandle>(1);
    return kSuccess;
  };
  modifier.embedder_api().Run = MOCK_ENGINE_PROC(Run, run);
  StubPostStartCalls(engine_);
  ASSERT_TRUE(engine_->RunEngine());
  modifier.SetRendererConfigType(kOpenGL);

  auto window = std::make_unique<TestTizenWindow>();
  FlutterTizenView view(kImplicitViewId, std::move(window), engine_,
                        FlutterDesktopRendererType::kEGL, 1.0);
  ASSERT_EQ(engine_->view(), &view);

  FlutterDesktopWindowProperties properties = {};
  properties.renderer_type = FlutterDesktopRendererType::kEGL;
  EXPECT_EQ(FlutterDesktopViewCreateFromNewWindowNonOwning(
                properties, reinterpret_cast<FlutterDesktopEngineRef>(engine_)),
            nullptr);
  EXPECT_EQ(engine_->view(), &view);
}

TEST_F(FlutterTizenEngineTest, SpawnUsesDefaultConfiguration) {
  auto parent =
      CreateEngine(FlutterDesktopUIThreadPolicy::kRunOnSeparateThread);
  SetRunning(parent.get());

  for (const char* route : {static_cast<const char*>(nullptr), ""}) {
    auto child =
        CreateEngine(FlutterDesktopUIThreadPolicy::kRunOnSeparateThread);
    EngineModifier modifier(child.get());
    StubPostStartCalls(child.get());

    bool spawn_called = false;
    auto spawn = [&spawn_called, child_engine = child.get()](
                     auto engine, const FlutterSpawnConfig* config,
                     auto engine_out) {
      spawn_called = true;
      auto expected_engine = reinterpret_cast<EngineHandle>(1);
      EXPECT_EQ(engine, expected_engine);
      EXPECT_NE(config, nullptr);
      EXPECT_EQ(config->struct_size, sizeof(FlutterSpawnConfig));
      EXPECT_EQ(config->dart_entrypoint, nullptr);
      EXPECT_EQ(config->dart_entrypoint_library, nullptr);
      EXPECT_STREQ(config->initial_route, "/");
      EXPECT_EQ(config->dart_entrypoint_argc, 0);
      EXPECT_EQ(config->dart_entrypoint_args, nullptr);
      EXPECT_EQ(config->user_data, child_engine);
      *engine_out = reinterpret_cast<EngineHandle>(2);
      return kSuccess;
    };
    modifier.embedder_api().Spawn = MOCK_ENGINE_PROC(Spawn, spawn);

    FlutterDesktopSpawnConfig config = {};
    config.struct_size = sizeof(FlutterDesktopSpawnConfig);
    config.initial_route = route;

    EXPECT_TRUE(child->SpawnEngine(parent.get(), config));
    EXPECT_TRUE(spawn_called);
    EXPECT_TRUE(child->IsRunning());
    EXPECT_NE(child->plugin_registrar(), nullptr);

    // The spawned engine is already running and cannot be run again.
    EXPECT_FALSE(child->RunEngine());
    EXPECT_TRUE(child->StopEngine());
    EXPECT_TRUE(parent->IsRunning());
  }
}

TEST_F(FlutterTizenEngineTest, SpawnPassesEntrypointArgumentsAndRoute) {
  auto parent =
      CreateEngine(FlutterDesktopUIThreadPolicy::kRunOnSeparateThread);
  SetRunning(parent.get());
  auto child = CreateEngine(FlutterDesktopUIThreadPolicy::kRunOnSeparateThread);
  EngineModifier modifier(child.get());
  StubPostStartCalls(child.get());

  const char* args[] = {"card-1", "--preview"};
  auto spawn = [child_engine = child.get()](auto engine,
                                            const FlutterSpawnConfig* config,
                                            auto engine_out) {
    EXPECT_STREQ(config->dart_entrypoint, "previewMain");
    EXPECT_STREQ(config->dart_entrypoint_library, "package:test/preview.dart");
    EXPECT_STREQ(config->initial_route, "/preview");
    EXPECT_EQ(config->dart_entrypoint_argc, 2);
    EXPECT_NE(config->dart_entrypoint_args, nullptr);
    EXPECT_STREQ(config->dart_entrypoint_args[0], "card-1");
    EXPECT_STREQ(config->dart_entrypoint_args[1], "--preview");
    EXPECT_EQ(config->user_data, child_engine);
    *engine_out = reinterpret_cast<EngineHandle>(2);
    return kSuccess;
  };
  modifier.embedder_api().Spawn = MOCK_ENGINE_PROC(Spawn, spawn);

  FlutterDesktopSpawnConfig config = {};
  config.struct_size = sizeof(FlutterDesktopSpawnConfig);
  config.dart_entrypoint = "previewMain";
  config.dart_entrypoint_library = "package:test/preview.dart";
  config.initial_route = "/preview";
  config.dart_entrypoint_argc = 2;
  config.dart_entrypoint_argv = args;

  EXPECT_TRUE(child->SpawnEngine(parent.get(), config));
}

TEST_F(FlutterTizenEngineTest, SpawnRejectsInvalidConfiguration) {
  auto parent =
      CreateEngine(FlutterDesktopUIThreadPolicy::kRunOnSeparateThread);
  SetRunning(parent.get());
  auto child = CreateEngine(FlutterDesktopUIThreadPolicy::kRunOnSeparateThread);
  EngineModifier modifier(child.get());

  bool spawn_called = false;
  auto spawn = [&spawn_called](auto engine, const FlutterSpawnConfig* config,
                               auto engine_out) {
    spawn_called = true;
    return kSuccess;
  };
  modifier.embedder_api().Spawn = MOCK_ENGINE_PROC(Spawn, spawn);

  FlutterDesktopSpawnConfig config = {};
  EXPECT_FALSE(child->SpawnEngine(parent.get(), config));

  config.struct_size = sizeof(FlutterDesktopSpawnConfig);
  config.dart_entrypoint_library = "package:test/preview.dart";
  EXPECT_FALSE(child->SpawnEngine(parent.get(), config));

  config = {};
  config.struct_size = sizeof(FlutterDesktopSpawnConfig);
  config.dart_entrypoint_argc = -1;
  EXPECT_FALSE(child->SpawnEngine(parent.get(), config));

  config.dart_entrypoint_argc = 1;
  EXPECT_FALSE(child->SpawnEngine(parent.get(), config));

  const char* args[] = {nullptr};
  config.dart_entrypoint_argv = args;
  EXPECT_FALSE(child->SpawnEngine(parent.get(), config));
  EXPECT_FALSE(spawn_called);
  EXPECT_FALSE(child->IsRunning());
}

TEST_F(FlutterTizenEngineTest, SpawnValidatesParentAndEngineResult) {
  FlutterDesktopSpawnConfig config = {};
  config.struct_size = sizeof(FlutterDesktopSpawnConfig);

  auto child = CreateEngine(FlutterDesktopUIThreadPolicy::kRunOnSeparateThread);
  EXPECT_FALSE(child->SpawnEngine(nullptr, config));
  EXPECT_FALSE(child->SpawnEngine(engine_, config));

  // The default fixture parent runs its UI isolate on the platform thread.
  SetRunning(engine_);
  EXPECT_FALSE(child->SpawnEngine(engine_, config));

  auto parent =
      CreateEngine(FlutterDesktopUIThreadPolicy::kRunOnSeparateThread);
  SetRunning(parent.get());
  EngineModifier modifier(child.get());
  modifier.embedder_api().Spawn = nullptr;
  EXPECT_FALSE(child->SpawnEngine(parent.get(), config));

  auto spawn = [](auto engine, const FlutterSpawnConfig* config,
                  auto engine_out) { return kInternalInconsistency; };
  modifier.embedder_api().Spawn = MOCK_ENGINE_PROC(Spawn, spawn);
  EXPECT_FALSE(child->SpawnEngine(parent.get(), config));
  EXPECT_FALSE(child->IsRunning());
}

TEST_F(FlutterTizenEngineTest,
       SpawnInitializesHeadedResourcesWhenViewAttached) {
  auto parent =
      CreateEngine(FlutterDesktopUIThreadPolicy::kRunOnSeparateThread);
  SetRunning(parent.get());
  EngineModifier(parent.get()).SetRendererConfigType(kOpenGL);
  auto child = CreateEngine(FlutterDesktopUIThreadPolicy::kRunOnSeparateThread);
  EngineModifier modifier(child.get());
  StubPostStartCalls(child.get());

  auto spawn = [](auto engine, const FlutterSpawnConfig* config,
                  auto engine_out) {
    *engine_out = reinterpret_cast<EngineHandle>(2);
    return kSuccess;
  };
  modifier.embedder_api().Spawn = MOCK_ENGINE_PROC(Spawn, spawn);

  FlutterDesktopSpawnConfig config = {};
  config.struct_size = sizeof(FlutterDesktopSpawnConfig);
  ASSERT_TRUE(child->SpawnEngine(parent.get(), config));

  EXPECT_TRUE(
      child->IsViewRendererCompatible(FlutterDesktopRendererType::kEGL));
  EXPECT_FALSE(
      child->IsViewRendererCompatible(FlutterDesktopRendererType::kEVulkan));
  EXPECT_EQ(child->texture_registrar(), nullptr);
  EXPECT_EQ(child->keyboard_channel(), nullptr);
  EXPECT_EQ(child->navigation_channel(), nullptr);
  EXPECT_FALSE(modifier.HasVsyncWaiter());

  {
    auto tizen_view = std::make_unique<TestTizenWindow>();
    FlutterTizenView view(kImplicitViewId, std::move(tizen_view), child.get(),
                          FlutterDesktopRendererType::kEGL);

    EXPECT_EQ(child->view(), &view);
    EXPECT_NE(child->texture_registrar(), nullptr);
    EXPECT_NE(child->keyboard_channel(), nullptr);
    EXPECT_NE(child->navigation_channel(), nullptr);
    EXPECT_TRUE(modifier.HasVsyncWaiter());
  }

  EXPECT_EQ(child->view(), nullptr);
  EXPECT_FALSE(child->IsRunning());
  EXPECT_EQ(child->renderer(), nullptr);
}

TEST_F(FlutterTizenEngineTest, RunningEngineValidatesViewRendererType) {
  EngineModifier modifier(engine_);

  EXPECT_TRUE(
      engine_->IsViewRendererCompatible(FlutterDesktopRendererType::kEGL));
  EXPECT_TRUE(
      engine_->IsViewRendererCompatible(FlutterDesktopRendererType::kEVulkan));

  SetRunning(engine_);
  modifier.SetRendererConfigType(kOpenGL);
  EXPECT_TRUE(
      engine_->IsViewRendererCompatible(FlutterDesktopRendererType::kEGL));
  EXPECT_FALSE(
      engine_->IsViewRendererCompatible(FlutterDesktopRendererType::kEVulkan));

  modifier.SetRendererConfigType(kVulkan);
  EXPECT_FALSE(
      engine_->IsViewRendererCompatible(FlutterDesktopRendererType::kEGL));
  EXPECT_TRUE(
      engine_->IsViewRendererCompatible(FlutterDesktopRendererType::kEVulkan));

  modifier.SetRendererConfigType(kSoftware);
  EXPECT_FALSE(
      engine_->IsViewRendererCompatible(FlutterDesktopRendererType::kEGL));
  EXPECT_FALSE(
      engine_->IsViewRendererCompatible(FlutterDesktopRendererType::kEVulkan));
}

TEST_F(FlutterTizenEngineTest, SendPlatformMessageWithoutResponse) {
  EngineModifier modifier(engine_);

  const char* channel = "test";
  const std::vector<uint8_t> test_message = {1, 2, 3, 4};

  // Without a response, SendPlatformMessage should be a simple pass-through.
  bool called = false;
  modifier.embedder_api().SendPlatformMessage = MOCK_ENGINE_PROC(
      SendPlatformMessage, ([&called, test_message](auto engine, auto message) {
        called = true;
        EXPECT_STREQ(message->channel, "test");
        EXPECT_EQ(message->message_size, test_message.size());
        EXPECT_EQ(memcmp(message->message, test_message.data(),
                         message->message_size),
                  0);
        EXPECT_EQ(message->response_handle, nullptr);
        return kSuccess;
      }));

  engine_->SendPlatformMessage(channel, test_message.data(),
                               test_message.size(), nullptr, nullptr);
  EXPECT_TRUE(called);
}

TEST_F(FlutterTizenEngineTest, SendPlatformMessageWithResponse) {
  EngineModifier modifier(engine_);

  const char* channel = "test";
  const std::vector<uint8_t> test_message = {1, 2, 3, 4};
  auto* dummy_response_handle =
      reinterpret_cast<FlutterPlatformMessageResponseHandle*>(5);
  const FlutterDesktopBinaryReply reply_handler = [](auto... args) {};
  void* reply_user_data = reinterpret_cast<void*>(6);

  // When a response is requested, a handle should be created, passed as part
  // of the message, and then released.
  bool create_response_handle_called = false;
  modifier.embedder_api().PlatformMessageCreateResponseHandle =
      MOCK_ENGINE_PROC(
          PlatformMessageCreateResponseHandle,
          ([&create_response_handle_called, &reply_handler, reply_user_data,
            dummy_response_handle](auto engine, auto reply, auto user_data,
                                   auto response_handle) {
            create_response_handle_called = true;
            EXPECT_EQ(reply, reply_handler);
            EXPECT_EQ(user_data, reply_user_data);
            EXPECT_NE(response_handle, nullptr);
            *response_handle = dummy_response_handle;
            return kSuccess;
          }));
  bool release_response_handle_called = false;
  modifier.embedder_api().PlatformMessageReleaseResponseHandle =
      MOCK_ENGINE_PROC(
          PlatformMessageReleaseResponseHandle,
          ([&release_response_handle_called, dummy_response_handle](
               auto engine, auto response_handle) {
            release_response_handle_called = true;
            EXPECT_EQ(response_handle, dummy_response_handle);
            return kSuccess;
          }));
  bool send_message_called = false;
  modifier.embedder_api().SendPlatformMessage = MOCK_ENGINE_PROC(
      SendPlatformMessage, ([&send_message_called, test_message,
                             dummy_response_handle](auto engine, auto message) {
        send_message_called = true;
        EXPECT_STREQ(message->channel, "test");
        EXPECT_EQ(message->message_size, test_message.size());
        EXPECT_EQ(memcmp(message->message, test_message.data(),
                         message->message_size),
                  0);
        EXPECT_EQ(message->response_handle, dummy_response_handle);
        return kSuccess;
      }));

  engine_->SendPlatformMessage(channel, test_message.data(),
                               test_message.size(), reply_handler,
                               reply_user_data);
  EXPECT_TRUE(create_response_handle_called);
  EXPECT_TRUE(release_response_handle_called);
  EXPECT_TRUE(send_message_called);
}

TEST_F(FlutterTizenEngineTest, UpdateAccessibilityFeatures) {
  EngineModifier modifier(engine_);
  int32_t received_flags = -1;
  modifier.embedder_api().UpdateAccessibilityFeatures = MOCK_ENGINE_PROC(
      UpdateAccessibilityFeatures,
      ([&received_flags](auto engine, FlutterAccessibilityFeature flags) {
        received_flags = flags;
        return kSuccess;
      }));

  for (bool invert_colors : {false, true}) {
    for (bool high_contrast : {false, true}) {
      for (bool accessible_navigation : {true, false}) {
        received_flags = -1;
        engine_->UpdateAccessibilityFeatures(invert_colors, high_contrast,
                                             accessible_navigation);
        EXPECT_EQ(
            received_flags,
            (invert_colors ? kFlutterAccessibilityFeatureInvertColors : 0) |
                (high_contrast ? kFlutterAccessibilityFeatureHighContrast : 0) |
                (accessible_navigation
                     ? kFlutterAccessibilityFeatureAccessibleNavigation
                     : 0));
      }
    }
  }
}

TEST_F(FlutterTizenEngineTest, AddPluginRegistrarDestructionCallback) {
  EngineModifier modifier(engine_);
  modifier.embedder_api().Run = MOCK_ENGINE_PROC(
      Run, ([](size_t version, const FlutterRendererConfig* config,
               const FlutterProjectArgs* args, void* user_data,
               FLUTTER_API_SYMBOL(FlutterEngine) * engine_out) {
        *engine_out = reinterpret_cast<FLUTTER_API_SYMBOL(FlutterEngine)>(1);
        return kSuccess;
      }));

  modifier.embedder_api().NotifyDisplayUpdate = MOCK_ENGINE_PROC(
      NotifyDisplayUpdate,
      ([](auto engine, FlutterEngineDisplaysUpdateType update_type,
          const FlutterEngineDisplay* displays,
          size_t display_count) { return kSuccess; }));

  // Stub out UpdateLocales and SendPlatformMessage as we don't have a fully
  // initialized engine instance.
  modifier.embedder_api().UpdateLocales = MOCK_ENGINE_PROC(
      UpdateLocales, ([](auto engine, const FlutterLocale** locales,
                         size_t locales_count) { return kSuccess; }));
  modifier.embedder_api().SendPlatformMessage =
      MOCK_ENGINE_PROC(SendPlatformMessage,
                       ([](auto engine, auto message) { return kSuccess; }));

  engine_->RunEngine();

  // Verify that destruction handlers don't overwrite each other.
  int result1 = 0;
  int result2 = 0;
  engine_->AddPluginRegistrarDestructionCallback(
      [](FlutterDesktopPluginRegistrarRef ref) {
        auto result = reinterpret_cast<int*>(ref);
        *result = 1;
      },
      reinterpret_cast<FlutterDesktopPluginRegistrarRef>(&result1));
  engine_->AddPluginRegistrarDestructionCallback(
      [](FlutterDesktopPluginRegistrarRef ref) {
        auto result = reinterpret_cast<int*>(ref);
        *result = 2;
      },
      reinterpret_cast<FlutterDesktopPluginRegistrarRef>(&result2));

  // Ensure that deallocation doesn't call the actual Shutdown with the bogus
  // engine pointer that the overridden Run returned.
  modifier.embedder_api().Shutdown = [](auto engine) { return kSuccess; };

  engine_->StopEngine();
  EXPECT_EQ(result1, 1);
  EXPECT_EQ(result2, 2);
}

}  // namespace testing
}  // namespace flutter
