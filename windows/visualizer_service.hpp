#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

#include "event_transport.hpp"
#include "key_event.hpp"
#include "visualizer_wire.hpp"

namespace takt {

class VisualizerService {
public:
    VisualizerService();
    ~VisualizerService();
    VisualizerService(const VisualizerService&) = delete;
    VisualizerService& operator=(const VisualizerService&) = delete;

    void set_enabled(bool enabled);
    bool enabled() const noexcept;
    void set_position(viz::Position position);
    viz::Position position() const noexcept;
    void set_dismiss_ms(uint32_t ms);
    uint16_t dismiss_ms() const noexcept;
    void set_follow_speed(double multiplier);
    double follow_speed() const noexcept;
    KeyEventTransport& transport() noexcept;

private:
    mutable std::mutex mutex_;
    std::atomic<bool> enabled_{false};
    std::atomic<viz::Position> position_{viz::kDefaultPosition};
    std::atomic<uint16_t> dismiss_ms_{viz::kDefaultDismissMs};
    std::atomic<uint8_t> follow_step_{viz::kDefaultFollowSpeedStep};
    KeyEventTransport transport_;
    std::jthread worker_;
};

} // namespace takt
