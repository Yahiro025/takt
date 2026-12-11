#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <cstdint>
#ifdef SW_MAX
#undef SW_MAX
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <exception>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "control_service.hpp"
#include "engine_controller.hpp"
#include "leak_guard.hpp"
#include "paths.hpp"
#include "settings.hpp"
#include "sound_pack.hpp"
#include "tray_win.hpp"
#include "win_env.hpp"

namespace {

std::string bus_name() {
    const char* env = std::getenv("TAKT_BUS_NAME");
    return env && *env ? env : "org.takt.Takt";
}

std::expected<void, std::string> preserve_asset_override(const std::string& value) {
    if (value.empty()) return {};
    if (_putenv_s("TAKT_ASSET_DIR", value.c_str()) != 0)
        return std::unexpected("takt: could not restore TAKT_ASSET_DIR override");
    return {};
}

takt::Settings current_settings(const takt::EngineController& engine) {
    const auto [tone_x, tone_y] = engine.tone();
    takt::Settings settings;
    settings.enabled = engine.enabled();
    settings.volume = engine.master_gain();
    settings.stereo_width = engine.stereo_width();
    settings.profile = engine.profile();
    settings.tone_x = tone_x;
    settings.tone_y = tone_y;
    settings.visualizer = engine.visualizer_enabled();
    settings.visualizer_position = takt::viz::to_string(engine.visualizer_position());
    settings.visualizer_dismiss_ms = engine.visualizer_dismiss_ms();
    settings.visualizer_follow_speed = static_cast<float>(engine.visualizer_follow_speed());
    return settings;
}

void save_now(const std::filesystem::path& path, const takt::Settings& settings) {
    if (auto result = takt::save_settings(path, settings); !result)
        std::fprintf(stderr, "takt: %s\n", result.error().c_str());
}

std::expected<takt::SoundBank, std::string> load_profile(const std::string& id, std::vector<std::string>& warnings) {
    if (id == "default") return takt::load_default_bank(takt::paths::asset_dir());
    for (const auto& pack : takt::list_packs()) {
        if (pack.id == id) return takt::load_pack(pack.dir, &warnings);
    }
    return std::unexpected("unknown profile: " + id);
}

std::expected<void, std::string> open_settings() {
    const auto directory = takt::win::exe_dir();
    if (directory.empty()) return std::unexpected("takt: could not determine the executable directory");
    const auto path = directory / L"takt-settings.exe";
    const auto result = reinterpret_cast<std::intptr_t>(
        ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, directory.c_str(), SW_SHOWNORMAL));
    if (result <= 32) return std::unexpected("takt: could not launch takt-settings.exe");
    return {};
}

takt::TrayMenuState tray_state(const takt::EngineController& engine) {
    takt::TrayMenuState state;
    state.enabled = engine.enabled();
    state.volume = engine.master_gain();
    state.stereo_width = engine.stereo_width();
    state.current_profile = engine.profile();
    state.profiles = engine.available_profiles();
    state.visualizer_enabled = engine.visualizer_enabled();
    state.visualizer_position = takt::viz::to_string(engine.visualizer_position());
    return state;
}
struct SaveContext {
    bool* dirty;
    const std::filesystem::path* path;
    takt::EngineController* engine;
};

bool has_guard_restarted_flag() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return false;
    bool found = false;
    for (int i = 1; i < argc; ++i) {
        if (std::wcscmp(argv[i], L"--guard-restarted") == 0) {
            found = true;
            break;
        }
    }
    LocalFree(argv);
    return found;
}

struct GuardRuntime {
    takt::guard::GuardConfig config;
    std::chrono::steady_clock::time_point started_at;
    std::chrono::steady_clock::time_point last_press_at;
    std::uint64_t last_press_count = 0;
    bool restarted = false;
    bool first_sample_done = false;
    bool over_on_first_sample = false;
    bool restart_requested = false;
    bool helper_error_logged = false;
    bool warn_logged = false;
    unsigned samples = 0;
    const takt::EngineController* engine = nullptr;
    GMainLoop* loop = nullptr;
    bool* quit_requested = nullptr;
};

double megabytes(std::uint64_t bytes) {
    return static_cast<double>(bytes) / (1024.0 * 1024.0);
}

gboolean guard_tick(gpointer data) {
    auto* guard = static_cast<GuardRuntime*>(data);
    const auto now = std::chrono::steady_clock::now();
    const std::uint64_t presses = guard->engine->counters().presses.load(std::memory_order_relaxed);
    if (presses != guard->last_press_count) {
        guard->last_press_count = presses;
        guard->last_press_at = now;
    }
    auto self_result = takt::guard::sample_self();
    if (!self_result) {
        std::fprintf(stderr, "takt: %s\n", self_result.error().c_str());
        return G_SOURCE_CONTINUE;
    }
    auto helper_result = takt::guard::sample_bus_helper();
    takt::guard::Sample helper{};
    if (helper_result) {
        helper = *helper_result;
    } else if (!guard->helper_error_logged) {
        guard->helper_error_logged = true;
        std::fprintf(stderr, "takt: %s; the Bus helper is unsampled\n", helper_result.error().c_str());
    }
    ++guard->samples;
    const auto elapsed_ms = [&](std::chrono::steady_clock::time_point since) {
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(now - since).count());
    };
    takt::guard::GuardInput input{*self_result, helper, elapsed_ms(guard->last_press_at),
                                  guard->restarted && elapsed_ms(guard->started_at) < guard->config.warn_only_ms,
                                  guard->over_on_first_sample};
    if (!guard->first_sample_done) {
        guard->first_sample_done = true;
        guard->over_on_first_sample = guard->restarted && takt::guard::over_limit(input, guard->config);
        input.over_on_first_sample = guard->over_on_first_sample;
    }
    const auto decision = takt::guard::decide(input, guard->config);
    if (guard->samples % 30 == 0) {
        std::fprintf(stderr,
                     "takt: guard engine handles=%u private=%.1fMB helper handles=%u private=%.1fMB combined=%.1fMB\n",
                     self_result->handles, megabytes(self_result->private_bytes), helper.handles,
                     megabytes(helper.private_bytes), megabytes(self_result->private_bytes + helper.private_bytes));
    }
    if (decision == takt::guard::Decision::Ok || decision == takt::guard::Decision::WaitForQuiet) {
        guard->warn_logged = false;
        return G_SOURCE_CONTINUE;
    }
    if (decision == takt::guard::Decision::WarnOnly) {
        if (!guard->warn_logged) {
            guard->warn_logged = true;
            std::fprintf(stderr, "takt: guard over limit, restart suppressed (%s)\n",
                         guard->over_on_first_sample ? "over the limit on the first sample"
                                                     : "restarted less than 10 minutes ago");
        }
        return G_SOURCE_CONTINUE;
    }
    const std::string snapshot = takt::guard::make_snapshot(input, decision);
    std::fprintf(stderr, "%s\n", snapshot.c_str());
    if (auto result = takt::guard::append_leak_log(takt::guard::default_leak_log_path(), snapshot); !result)
        std::fprintf(stderr, "takt: %s\n", result.error().c_str());
    guard->restart_requested = true;
    *guard->quit_requested = true;
    if (g_main_loop_is_running(guard->loop)) g_main_loop_quit(guard->loop);
    return G_SOURCE_REMOVE;
}

} // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) try {
    const bool guard_restarted = has_guard_restarted_flag();
    const char* asset_env = std::getenv("TAKT_ASSET_DIR");
    const std::string asset_override = asset_env ? asset_env : "";
    if (auto result = takt::win::setup_windows_env(true); !result) {
        std::fprintf(stderr, "%s\n", result.error().c_str());
        return 1;
    }
    if (auto result = preserve_asset_override(asset_override); !result) {
        std::fprintf(stderr, "%s\n", result.error().c_str());
        return 1;
    }

    const auto settings_path = takt::default_settings_path();
    std::vector<std::string> settings_warnings;
    takt::Settings settings = takt::load_settings(settings_path, &settings_warnings);
    if (!settings_warnings.empty())
        std::fprintf(stderr, "takt: settings loaded with %zu non-fatal warning(s)\n", settings_warnings.size());
    bool settings_dirty = false;

    std::string profile_id = settings.profile;
    std::vector<std::string> pack_warnings;
    auto samples = load_profile(profile_id, pack_warnings);
    if (!samples) {
        std::fprintf(stderr, "takt: profile load failed; using the built-in profile\n");
        profile_id = "default";
        settings_dirty = true;
        samples = load_profile(profile_id, pack_warnings);
        if (!samples) {
            std::fprintf(stderr, "takt: built-in profile failed to load\n");
            return 1;
        }
    }
    if (!pack_warnings.empty())
        std::fprintf(stderr, "takt: profile loaded with %zu non-fatal warning(s)\n", pack_warnings.size());

    takt::EngineController engine(std::move(*samples), takt::MixerVariation{}, profile_id);
    engine.set_enabled(settings.enabled);
    engine.set_master_gain(settings.volume);
    engine.set_stereo_width(settings.stereo_width);
    engine.set_tone(settings.tone_x, settings.tone_y);
    engine.set_visualizer_position(
        takt::viz::position_from_string(settings.visualizer_position).value_or(takt::viz::kDefaultPosition));
    engine.set_visualizer_dismiss_ms(settings.visualizer_dismiss_ms);
    engine.set_visualizer_follow_speed(settings.visualizer_follow_speed);

    GMainLoop* loop = g_main_loop_new(nullptr, FALSE);
    if (!loop) {
        std::fprintf(stderr, "takt: could not create GLib main loop\n");
        return 1;
    }
    bool quit_requested = false;
    std::unique_ptr<takt::TrayWin> tray;
    std::unique_ptr<takt::ControlService> control;
    auto refresh_and_mark_dirty = [&] {
        settings_dirty = true;
        if (tray) {
            if (auto result = tray->update(tray_state(engine)); !result)
                std::fprintf(stderr, "takt: %s\n", result.error().c_str());
        }
        if (control) control->notify_state_changed();
    };

    takt::ControlHandlers handlers;
    handlers.get_state = [&] {
        return takt::ControlState{engine.enabled(), engine.master_gain(), engine.stereo_width(), engine.profile()};
    };
    handlers.set_enabled = [&](bool enabled) { engine.set_enabled(enabled); refresh_and_mark_dirty(); };
    handlers.set_volume = [&](double volume) {
        engine.set_master_gain(static_cast<float>(std::clamp(volume, 0.0, 1.0)));
        refresh_and_mark_dirty();
    };
    handlers.set_stereo_width = [&](double width) {
        engine.set_stereo_width(static_cast<float>(std::clamp(width, 0.0, 2.0)));
        refresh_and_mark_dirty();
    };
    handlers.set_profile = [&](const std::string& id) -> std::expected<void, std::string> {
        auto result = engine.set_profile(id);
        if (result) refresh_and_mark_dirty();
        return result;
    };
    handlers.list_profiles = [&] {
        std::vector<std::string> ids;
        for (const auto& pack : engine.available_profiles()) ids.push_back(pack.id);
        return ids;
    };
    handlers.list_profiles_detailed = [&] {
        std::vector<std::pair<std::string, std::string>> profiles;
        for (const auto& pack : engine.available_profiles()) profiles.emplace_back(pack.id, pack.name);
        return profiles;
    };
    handlers.get_tone = [&] {
        const auto [x, y] = engine.tone();
        return std::pair<double, double>{x, y};
    };
    handlers.set_tone = [&](double x, double y) {
        engine.set_tone(static_cast<float>(x), static_cast<float>(y));
        refresh_and_mark_dirty();
    };
    handlers.device_connected = [&] { return engine.device_connected(); };
    handlers.get_visualizer = [&] {
        return takt::VisualizerState{engine.visualizer_enabled(), engine.visualizer_position(),
                                     engine.visualizer_dismiss_ms(), engine.visualizer_follow_speed()};
    };
    handlers.set_visualizer = [&](bool enabled) { engine.set_visualizer_enabled(enabled); refresh_and_mark_dirty(); };
    handlers.set_visualizer_position = [&](takt::viz::Position position) {
        engine.set_visualizer_position(position);
        refresh_and_mark_dirty();
    };
    handlers.set_visualizer_dismiss = [&](uint32_t ms) {
        engine.set_visualizer_dismiss_ms(ms);
        refresh_and_mark_dirty();
    };
    handlers.set_visualizer_follow_speed = [&](double speed) {
        engine.set_visualizer_follow_speed(speed);
        refresh_and_mark_dirty();
    };
    handlers.quit = [&] {
        quit_requested = true;
        if (g_main_loop_is_running(loop)) g_main_loop_quit(loop);
    };

    auto control_result = takt::ControlService::create(bus_name(), std::move(handlers));
    if (!control_result) {
        std::fprintf(stderr, "takt: %s\n", control_result.error().c_str());
        g_main_loop_unref(loop);
        return 1;
    }
    control = std::move(*control_result);
    const auto name_result = control->start();
    if (!name_result) {
        std::fprintf(stderr, "takt: session bus unavailable: %s\n", name_result.error().c_str());
        g_main_loop_unref(loop);
        return 1;
    }
    if (!*name_result) {
        if (auto result = open_settings(); !result) std::fprintf(stderr, "%s\n", result.error().c_str());
        g_main_loop_unref(loop);
        return 3;
    }

    if (auto result = engine.start(); !result) {
        std::fprintf(stderr, "takt: engine failed to start\n");
        control.reset();
        g_main_loop_unref(loop);
        return 1;
    }
    engine.set_visualizer_enabled(settings.visualizer);
    std::fprintf(stderr, "takt: engine started (%u Hz, %u channels, 32 voices), profile \"%s\"\n",
                 takt::kNativeSampleRate, takt::kNativeChannels, profile_id.c_str());

    takt::TrayActions actions;
    actions.toggle_enabled = [&] { engine.set_enabled(!engine.enabled()); };
    actions.set_volume = [&](float volume) { engine.set_master_gain(volume); };
    actions.set_stereo_width = [&](float width) { engine.set_stereo_width(width); };
    actions.set_profile = [&](const std::string& id) {
        if (auto result = engine.set_profile(id); !result)
            std::fprintf(stderr, "takt: profile switch failed\n");
    };
    actions.toggle_visualizer = [&] { engine.set_visualizer_enabled(!engine.visualizer_enabled()); };
    actions.set_visualizer_position = [&](const std::string& value) {
        if (auto position = takt::viz::position_from_string(value)) engine.set_visualizer_position(*position);
    };
    actions.open_settings = [] {
        if (auto result = open_settings(); !result) std::fprintf(stderr, "%s\n", result.error().c_str());
    };
    actions.quit = [&] {
        quit_requested = true;
        if (g_main_loop_is_running(loop)) g_main_loop_quit(loop);
    };

    auto tray_result = takt::TrayWin::create(tray_state(engine), std::move(actions), refresh_and_mark_dirty,
                                              g_main_context_default());
    if (!tray_result) {
        std::fprintf(stderr, "takt: %s\n", tray_result.error().c_str());
        control.reset();
        engine.stop();
        g_main_loop_unref(loop);
        return 1;
    }
    tray = std::move(*tray_result);
    if (auto result = tray->start(); !result) {
        std::fprintf(stderr, "takt: %s\n", result.error().c_str());
        tray.reset();
        control.reset();
        engine.stop();
        g_main_loop_unref(loop);
        return 1;
    }
    if (guard_restarted) {
        if (auto result = tray->notify("TAKT", "TAKT restarted to free memory"); !result)
            std::fprintf(stderr, "takt: %s\n", result.error().c_str());
    }

    GuardRuntime guard;
    guard.config = takt::guard::config_from_env();
    guard.started_at = std::chrono::steady_clock::now();
    guard.last_press_at = guard.started_at;
    guard.last_press_count = engine.counters().presses.load(std::memory_order_relaxed);
    guard.restarted = guard_restarted;
    guard.engine = &engine;
    guard.loop = loop;
    guard.quit_requested = &quit_requested;
    const guint guard_timer_id = g_timeout_add(10000, guard_tick, &guard);

    SaveContext save_context{&settings_dirty, &settings_path, &engine};
    const guint save_timer_id = g_timeout_add(500, [](gpointer user_data) -> gboolean {
        auto* context = static_cast<SaveContext*>(user_data);
        if (*context->dirty) {
            *context->dirty = false;
            save_now(*context->path, current_settings(*context->engine));
        }
        return G_SOURCE_CONTINUE;
    }, &save_context);

    if (settings_dirty) {
        settings_dirty = false;
        save_now(settings_path, current_settings(engine));
    }
    if (!quit_requested) g_main_loop_run(loop);

    tray->stop();
    control->stop();
    if (guard_timer_id && !guard.restart_requested) g_source_remove(guard_timer_id);
    if (save_timer_id) g_source_remove(save_timer_id);
    while (g_main_context_pending(nullptr)) g_main_context_iteration(nullptr, FALSE);
    tray.reset();
    control.reset();
    const takt::Settings final_settings = current_settings(engine);
    engine.stop();
    save_now(settings_path, final_settings);

    if (guard.restart_requested) {
        if (auto result = takt::guard::kill_bus_helpers(); !result)
            std::fprintf(stderr, "takt: %s\n", result.error().c_str());
        if (auto result = takt::guard::spawn_restarted(); !result)
            std::fprintf(stderr, "takt: %s\n", result.error().c_str());
        g_main_loop_unref(loop);
        return 0;
    }

    const auto& counters = engine.counters();
    std::fprintf(stderr, "presses: %llu\n", static_cast<unsigned long long>(counters.presses.load()));
    std::fprintf(stderr, "releases: %llu\n", static_cast<unsigned long long>(counters.releases.load()));
    std::fprintf(stderr, "repeats: %llu\n", static_cast<unsigned long long>(counters.repeats.load()));
    std::fprintf(stderr, "consumed total: %llu\n", static_cast<unsigned long long>(counters.consumed_total.load()));
    std::fprintf(stderr, "budget exhausted: %llu\n", static_cast<unsigned long long>(counters.budget_exhausted.load()));
    std::fprintf(stderr, "dropped events: %llu\n", static_cast<unsigned long long>(engine.transport_dropped_count()));
    std::fprintf(stderr, "voices started: %llu\n", static_cast<unsigned long long>(counters.voices_started.load()));
    std::fprintf(stderr, "voices dropped: %llu\n", static_cast<unsigned long long>(counters.voices_dropped.load()));
    g_main_loop_unref(loop);
    return 0;
} catch (const std::exception&) {
    std::fprintf(stderr, "takt: startup/runtime failure\n");
    return 1;
} catch (...) {
    std::fprintf(stderr, "takt: startup/runtime failure\n");
    return 1;
}
