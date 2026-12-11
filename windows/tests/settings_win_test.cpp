// Windows persistence tests for windows/settings_win.cpp: defaults on a
// missing file, a full-field save/load round-trip, save-replaces-save, a
// non-ASCII directory name, and the empty-path error. No UI, no registry.

#include "settings.hpp"

#include <cassert>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>

using namespace takt;
namespace fs = std::filesystem;

namespace {

fs::path unique_temp_dir() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path dir = fs::temp_directory_path() / ("takt-settings-win-" + std::to_string(stamp));
    std::error_code ec;
    fs::create_directories(dir, ec);
    assert(!ec);
    return dir;
}

bool same_settings(const Settings& a, const Settings& b) {
    return a.enabled == b.enabled && a.volume == b.volume && a.stereo_width == b.stereo_width &&
           a.profile == b.profile && a.tone_x == b.tone_x && a.tone_y == b.tone_y &&
           a.visualizer == b.visualizer && a.visualizer_position == b.visualizer_position &&
           a.visualizer_dismiss_ms == b.visualizer_dismiss_ms &&
           a.visualizer_follow_speed == b.visualizer_follow_speed;
}

Settings sample_settings() {
    Settings s;
    s.enabled = false;
    s.volume = 0.375f;
    s.stereo_width = 1.5f;
    s.profile = "cherry_blue";
    s.tone_x = -0.5f;
    s.tone_y = 0.25f;
    s.visualizer = false;
    s.visualizer_position = "top-right";
    s.visualizer_dismiss_ms = 2750;
    s.visualizer_follow_speed = 2.5f;
    return s;
}

void test_missing_file_gives_defaults(const fs::path& root) {
    const Settings defaults = load_settings(root / "missing.ini");
    assert(defaults.enabled);
    assert(defaults.volume == 1.0f);
    assert(defaults.stereo_width == 1.0f);
    assert(defaults.profile == "default");
    assert(defaults.tone_x == 0.0f);
    assert(defaults.tone_y == 0.0f);
    assert(defaults.visualizer);
    assert(defaults.visualizer_position == "follow-cursor");
    assert(defaults.visualizer_dismiss_ms == 1000);
    assert(defaults.visualizer_follow_speed == 1.0f);
}

void test_save_load_round_trips_every_field(const fs::path& root) {
    const fs::path path = root / "round-trip.ini";
    const Settings saved = sample_settings();
    assert(save_settings(path, saved));
    assert(same_settings(load_settings(path), saved));
}

void test_second_save_replaces_the_first(const fs::path& root) {
    const fs::path path = root / "replace.ini";
    assert(save_settings(path, sample_settings()));
    Settings second = sample_settings();
    second.enabled = true;
    second.volume = 0.125f;
    second.profile = "gateron_yellow";
    second.visualizer_position = "bottom-left";
    second.visualizer_dismiss_ms = 500;
    assert(save_settings(path, second));
    const Settings loaded = load_settings(path);
    assert(same_settings(loaded, second));
    assert(loaded.volume == 0.125f); // the first save's values are replaced, not merged
}

void test_non_ascii_directory_round_trips(const fs::path& root) {
    // "tä st" from a wide literal: the name is exact regardless of the
    // process codepage, unlike a narrow source literal.
    const fs::path path = root / fs::path(L"t\u00e4 st") / "settings.ini";
    const Settings saved = sample_settings();
    assert(save_settings(path, saved));
    assert(fs::exists(path));
    assert(same_settings(load_settings(path), saved));
}

void test_empty_path_is_an_error() {
    const auto result = save_settings(fs::path(), sample_settings());
    assert(!result);
    assert(!result.error().empty());
}

} // namespace

int main() {
    const fs::path root = unique_temp_dir();
    test_missing_file_gives_defaults(root);
    test_save_load_round_trips_every_field(root);
    test_second_save_replaces_the_first(root);
    test_non_ascii_directory_round_trips(root);
    test_empty_path_is_an_error();
    std::error_code ec;
    fs::remove_all(root, ec);
    std::printf("settings_win_test: OK\n");
    return 0;
}
