#include "engine_controller.hpp"

#include <cstdio>
#include <utility>
#include <vector>

#include "paths.hpp"

namespace takt {

EngineController::EngineController(SoundBank samples, MixerVariation variation, std::string profile_id)
    : audio_(std::move(samples), variation), profile_(std::move(profile_id)) {}

EngineController::~EngineController() { stop(); }

std::expected<void, std::string> EngineController::start() {
    std::lock_guard<std::mutex> lock(lifecycle_mutex_);
    if (auto result = audio_.start(transport_); !result) return result;
    if (auto result = capture_.start(transport_); !result) {
        audio_.stop();
        return result;
    }
    return {};
}

void EngineController::stop() {
    std::lock_guard<std::mutex> lock(lifecycle_mutex_);
    capture_.set_visualizer_transport(nullptr);
    visualizer_.set_enabled(false);
    capture_.stop();
    audio_.stop();
}

void EngineController::set_visualizer_enabled(bool enabled) {
    if (enabled) capture_.set_visualizer_transport(&visualizer_.transport());
    visualizer_.set_enabled(enabled);
    if (!enabled) capture_.set_visualizer_transport(nullptr);
}

void EngineController::set_visualizer_position(viz::Position position) {
    visualizer_.set_position(position);
}

std::string EngineController::profile() const {
    std::lock_guard<std::mutex> lock(profile_mutex_);
    return profile_;
}

std::expected<void, std::string> EngineController::set_profile(std::string_view id) {
    const std::string id_string(id);
    std::vector<std::string> warnings;
    auto bank = [&]() -> std::expected<SoundBank, std::string> {
        if (id_string == "default") return load_default_bank(paths::asset_dir());
        for (const auto& pack : list_packs())
            if (pack.id == id_string) return load_pack(pack.dir, &warnings);
        return std::unexpected("could not load profile");
    }();
    if (!warnings.empty())
        std::fprintf(stderr, "takt: profile has %zu non-fatal warning(s)\n", warnings.size());
    if (!bank) return std::unexpected("could not load profile");

    {
        std::lock_guard<std::mutex> lock(lifecycle_mutex_);
        audio_.swap_bank(std::make_unique<const SoundBank>(std::move(*bank)));
    }
    std::lock_guard<std::mutex> lock(profile_mutex_);
    profile_ = id_string;
    return {};
}

} // namespace takt
