#pragma once
#include <gio/gio.h>

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "visualizer_wire.hpp"

namespace takt {

struct ControlState {
    bool enabled;
    double volume;
    double stereo_width;
    std::string profile;
};

struct VisualizerState {
    bool enabled;
    viz::Position position;
    uint16_t dismiss_ms;
    double follow_speed;
};

struct ControlHandlers {
    std::function<ControlState()> get_state;
    std::function<void(bool)> set_enabled;
    std::function<void(double)> set_volume;
    std::function<void(double)> set_stereo_width;
    std::function<std::expected<void, std::string>(const std::string&)> set_profile;
    std::function<std::vector<std::string>()> list_profiles;
    std::function<std::vector<std::pair<std::string, std::string>>()> list_profiles_detailed;
    std::function<std::pair<double, double>()> get_tone;
    std::function<void(double, double)> set_tone;
    std::function<bool()> device_connected;
    std::function<void()> quit;
    std::function<VisualizerState()> get_visualizer;
    std::function<void(bool)> set_visualizer;
    std::function<void(viz::Position)> set_visualizer_position;
    std::function<void(uint32_t)> set_visualizer_dismiss;
    std::function<void(double)> set_visualizer_follow_speed;
};

class ControlService {
public:
    struct State;
    static std::expected<std::unique_ptr<ControlService>, std::string> create(std::string bus_name,
                                                                               ControlHandlers handlers) noexcept;
    ~ControlService();
    ControlService(const ControlService&) = delete;
    ControlService& operator=(const ControlService&) = delete;

    // true means the name was acquired; false means another TAKT instance owns it.
    std::expected<bool, std::string> start() noexcept;
    void stop() noexcept;
    void notify_state_changed() noexcept;

private:
    ControlService(std::string bus_name, ControlHandlers handlers);
    std::shared_ptr<State> state_;
};

int run_ctl(const std::vector<std::string>& args, const std::string& bus_name);

} // namespace takt
