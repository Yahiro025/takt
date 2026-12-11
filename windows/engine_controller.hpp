#pragma once

#include <expected>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "audio_boundary.hpp"
#include "event_transport.hpp"
#include "input_capture.hpp"
#include "sound_pack.hpp"
#include "visualizer_service.hpp"
#include "visualizer_wire.hpp"

namespace takt {

class EngineController {
public:
    explicit EngineController(SoundBank samples, MixerVariation variation = {}, std::string profile_id = "default");
    ~EngineController();
    EngineController(const EngineController&) = delete;
    EngineController& operator=(const EngineController&) = delete;

    std::expected<void, std::string> start();
    void stop();

    void set_enabled(bool enabled) noexcept { audio_.set_enabled(enabled); }
    bool enabled() const noexcept { return audio_.enabled(); }
    void set_master_gain(float gain) noexcept { audio_.set_master_gain(gain); }
    float master_gain() const noexcept { return audio_.master_gain(); }
    void set_stereo_width(float width) noexcept { audio_.set_stereo_width(width); }
    float stereo_width() const noexcept { return audio_.stereo_width(); }
    void set_tone(float x, float y) { audio_.set_tone(x, y); }
    std::pair<float, float> tone() const noexcept { return audio_.tone(); }

    std::vector<PackInfo> available_profiles() const { return list_packs(); }
    std::string profile() const;
    std::expected<void, std::string> set_profile(std::string_view id);

    const AudioBoundaryCounters& counters() const { return audio_.counters(); }
    uint64_t transport_dropped_count() const noexcept { return transport_.dropped_count(); }
    bool device_connected() const noexcept { return capture_.connected(); }

    void set_visualizer_enabled(bool enabled);
    bool visualizer_enabled() const noexcept { return visualizer_.enabled(); }
    void set_visualizer_position(viz::Position position);
    viz::Position visualizer_position() const noexcept { return visualizer_.position(); }
    void set_visualizer_dismiss_ms(uint32_t ms) { visualizer_.set_dismiss_ms(ms); }
    uint16_t visualizer_dismiss_ms() const noexcept { return visualizer_.dismiss_ms(); }
    void set_visualizer_follow_speed(double multiplier) { visualizer_.set_follow_speed(multiplier); }
    double visualizer_follow_speed() const noexcept { return visualizer_.follow_speed(); }

private:
    KeyEventTransport transport_;
    AudioBoundary audio_;
    InputCapture capture_;
    VisualizerService visualizer_;
    mutable std::mutex lifecycle_mutex_;
    mutable std::mutex profile_mutex_;
    std::string profile_;
};

} // namespace takt
