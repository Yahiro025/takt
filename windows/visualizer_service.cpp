#include "visualizer_service.hpp"

#include "overlay_win.hpp"

namespace takt {

VisualizerService::VisualizerService() = default;

VisualizerService::~VisualizerService() {
    set_enabled(false);
}

void VisualizerService::set_enabled(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (enabled_.load(std::memory_order_relaxed) == enabled && worker_.joinable() == enabled) return;
    enabled_.store(enabled, std::memory_order_relaxed);
    if (enabled) {
        if (worker_.joinable()) return;
        worker_ = std::jthread([this](std::stop_token stoken) {
            OverlayWin overlay(transport_, position_, dismiss_ms_);
            (void)overlay.run(stoken);
        });
    } else {
        if (worker_.joinable()) {
            worker_.request_stop();
            worker_.join();
        }
        worker_ = std::jthread{};
    }
}

bool VisualizerService::enabled() const noexcept {
    return enabled_.load(std::memory_order_relaxed);
}

void VisualizerService::set_position(viz::Position position) {
    position_.store(position, std::memory_order_relaxed);
}

viz::Position VisualizerService::position() const noexcept {
    return position_.load(std::memory_order_relaxed);
}

void VisualizerService::set_dismiss_ms(uint32_t ms) {
    if (ms < viz::kMinDismissMs) ms = viz::kMinDismissMs;
    if (ms > viz::kMaxDismissMs) ms = viz::kMaxDismissMs;
    dismiss_ms_.store(static_cast<uint16_t>(ms), std::memory_order_relaxed);
}

uint16_t VisualizerService::dismiss_ms() const noexcept {
    return dismiss_ms_.load(std::memory_order_relaxed);
}

void VisualizerService::set_follow_speed(double multiplier) {
    follow_step_.store(viz::follow_speed_to_step(multiplier), std::memory_order_relaxed);
}

double VisualizerService::follow_speed() const noexcept {
    return viz::follow_speed_from_step(follow_step_.load(std::memory_order_relaxed));
}

KeyEventTransport& VisualizerService::transport() noexcept {
    return transport_;
}

} // namespace takt
