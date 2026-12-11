#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>


#include "event_transport.hpp"
#include "key_event.hpp"
#include "sample_mixer.hpp"

namespace takt {

struct AudioBoundaryCounters {
    std::atomic<uint64_t> voices_started{0};
    std::atomic<uint64_t> voices_dropped{0};
    std::atomic<uint64_t> presses{0};
    std::atomic<uint64_t> releases{0};
    std::atomic<uint64_t> repeats{0};
    std::atomic<uint64_t> consumed_total{0};
    std::atomic<uint64_t> budget_exhausted{0};
    static_assert(std::atomic<uint64_t>::is_always_lock_free,
                  "AudioBoundary's RT counters must be lock-free");
};

inline constexpr std::size_t kMaxEventsPerCallback = 32;

class AudioBoundary {
public:
    explicit AudioBoundary(SoundBank samples = {}, MixerVariation variation = {});
    ~AudioBoundary();
    AudioBoundary(const AudioBoundary&) = delete;
    AudioBoundary& operator=(const AudioBoundary&) = delete;

    std::expected<void, std::string> start(KeyEventTransport& transport);
    void stop();

    const AudioBoundaryCounters& counters() const { return counters_; }

    void set_enabled(bool enabled) noexcept { mixer_.set_enabled(enabled); }
    bool enabled() const noexcept { return mixer_.enabled(); }
    void set_master_gain(float gain) noexcept { mixer_.set_master_gain(gain); }
    float master_gain() const noexcept { return mixer_.master_gain(); }
    void set_stereo_width(float width) noexcept { mixer_.set_stereo_width(width); }
    float stereo_width() const noexcept { return mixer_.stereo_width(); }
    void set_tone(float x, float y) { mixer_.set_tone(x, y); }
    std::pair<float, float> tone() const noexcept { return mixer_.tone(); }

    void swap_bank(std::unique_ptr<const SoundBank> bank);
    std::size_t retired_bank_count() const noexcept { return retired_.size(); }

    void set_open_stream_error_for_test(long result) noexcept {
        test_open_stream_error_.store(result, std::memory_order_release);
    }
    void set_render_error_for_test(long result) noexcept {
        test_render_error_.store(result, std::memory_order_release);
    }
    void trigger_device_change_for_test() noexcept;
    bool is_thread_alive() const noexcept {
        return thread_alive_.load(std::memory_order_acquire);
    }
    uint32_t stream_reopen_count() const noexcept {
        return stream_reopen_count_.load(std::memory_order_acquire);
    }

private:
    void audio_thread_main() noexcept;
    void process(float* stereo_output, uint32_t frames) noexcept;
    void signal_startup(long result) noexcept;

    KeyEventTransport* transport_ = nullptr;
    SampleMixer mixer_;
    AudioBoundaryCounters counters_;
    void* stop_event_ = nullptr;
    void* device_changed_event_ = nullptr;
    void* startup_event_ = nullptr;
    std::thread audio_thread_;
    std::atomic<long> startup_result_{0};
    std::atomic<long> test_open_stream_error_{0};
    std::atomic<long> test_render_error_{0};
    std::atomic<bool> thread_alive_{false};
    std::atomic<uint32_t> stream_reopen_count_{0};
    bool startup_signaled_ = false;
    bool started_ = false;
    std::vector<std::unique_ptr<const SoundBank>> retired_;
};

} // namespace takt
