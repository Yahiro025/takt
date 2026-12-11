#pragma once

#include <gio/gio.h>

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "sound_pack.hpp"
#include "visualizer_wire.hpp"

namespace takt {

struct MenuItem {
    enum class Kind { Standard, Separator, Checkmark, Radio };
    int32_t id = 0;
    std::string label;
    Kind kind = Kind::Standard;
    bool enabled = true;
    bool visible = true;
    bool checked = false;
    std::vector<MenuItem> children;
};

struct TrayMenuState {
    bool enabled = false;
    float volume = 0.0f;
    float stereo_width = 0.0f;
    std::string current_profile;
    std::vector<PackInfo> profiles;
    bool visualizer_enabled = false;
    std::string visualizer_position = "bottom-center";
};

inline constexpr int32_t kTrayIdSoundOn = 1;
inline constexpr int32_t kTrayIdVolumeMenu = 10;
inline constexpr int32_t kTrayIdVolume25 = 11;
inline constexpr int32_t kTrayIdVolume50 = 12;
inline constexpr int32_t kTrayIdVolume75 = 13;
inline constexpr int32_t kTrayIdVolume100 = 14;
inline constexpr int32_t kTrayIdWidthMenu = 20;
inline constexpr int32_t kTrayIdWidthMono = 21;
inline constexpr int32_t kTrayIdWidthNarrow = 22;
inline constexpr int32_t kTrayIdWidthNormal = 23;
inline constexpr int32_t kTrayIdWidthWide = 24;
inline constexpr int32_t kTrayIdWidthExtraWide = 25;
inline constexpr int32_t kTrayIdSwitchMenu = 30;
inline constexpr int32_t kTrayIdFetchHint = 31;
inline constexpr int32_t kTrayIdVisualizer = 50;
inline constexpr int32_t kTrayIdVisualizerPositionMenu = 51;
inline constexpr int32_t kTrayIdVisualizerPosTopLeft = 52;
inline constexpr int32_t kTrayIdVisualizerPosTopCenter = 53;
inline constexpr int32_t kTrayIdVisualizerPosTopRight = 54;
inline constexpr int32_t kTrayIdVisualizerPosBottomLeft = 55;
inline constexpr int32_t kTrayIdVisualizerPosBottomCenter = 56;
inline constexpr int32_t kTrayIdVisualizerPosBottomRight = 57;
inline constexpr int32_t kTrayIdVisualizerPosFollowCursor = 58;
inline constexpr int32_t kTrayIdProfileBase = 100;
inline constexpr int32_t kTrayIdBrandHeaderBase = 1000;
inline constexpr int32_t kTrayIdSeparator = 40;
inline constexpr int32_t kTrayIdSettings = 42;
inline constexpr int32_t kTrayIdQuit = 41;

struct TrayActions {
    std::function<void()> toggle_enabled;
    std::function<void(float)> set_volume;
    std::function<void(float)> set_stereo_width;
    std::function<void(const std::string&)> set_profile;
    std::function<void()> toggle_visualizer;
    std::function<void(const std::string&)> set_visualizer_position;
    std::function<void()> open_settings;
    std::function<void()> quit;
};

std::vector<MenuItem> build_tray_menu(const TrayMenuState& state);
void dispatch_tray_menu_click(int32_t id, const std::vector<PackInfo>& profiles, const TrayActions& actions);

class TrayWin {
public:
    static std::expected<std::unique_ptr<TrayWin>, std::string> create(
        TrayMenuState state, TrayActions actions, std::function<void()> on_change, GMainContext* context) noexcept;
    ~TrayWin();
    TrayWin(const TrayWin&) = delete;
    TrayWin& operator=(const TrayWin&) = delete;

    std::expected<void, std::string> start() noexcept;
    std::expected<void, std::string> update(TrayMenuState state) noexcept;
    std::expected<void, std::string> notify(const std::string& title, const std::string& text) noexcept;
    void stop() noexcept;

private:
    struct Impl;
    explicit TrayWin(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

} // namespace takt
