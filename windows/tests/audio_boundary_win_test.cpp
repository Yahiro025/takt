#include "audio_boundary.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <audioclient.h>

#include <cassert>
#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>

namespace {

takt::SoundBank make_test_bank(float amp = 0.2f) {
    takt::SoundBank bank;
    bank.samples.push_back(takt::Sample{{amp, -amp, amp, -amp}});
    bank.press[1] = {0, 1}; // KEY_ESC
    return bank;
}

bool wait_condition(std::chrono::milliseconds timeout, auto&& predicate) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return predicate();
}

void test_render_error_recovery() {
    std::printf("[test_render_error_recovery] starting\n");
    takt::KeyEventTransport transport;
    takt::AudioBoundary audio(make_test_bank());

    const auto start_result = audio.start(transport);
    assert(start_result.has_value());
    assert(audio.is_thread_alive());
    assert(audio.stream_reopen_count() >= 1);

    // Initial event consumption
    assert(transport.try_push({1, takt::KeyEventKind::Down, 1}));
    const bool consumed_initial = wait_condition(std::chrono::milliseconds(1000), [&] {
        return audio.counters().consumed_total.load() >= 1;
    });
    assert(consumed_initial);
    assert(audio.counters().voices_started.load() >= 1);

    // Inject non-AUDCLNT_E_DEVICE_INVALIDATED error during render callback
    std::printf("[test_render_error_recovery] injecting AUDCLNT_E_DEVICE_IN_USE\n");
    audio.set_render_error_for_test(AUDCLNT_E_DEVICE_IN_USE);

    // Give render loop time to hit the error and handle it
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Audio thread must remain alive!
    const bool alive_after_error = audio.is_thread_alive();
    std::printf("[test_render_error_recovery] audio thread alive: %d\n", alive_after_error ? 1 : 0);
    assert(alive_after_error);

    // Stream must recover and reopen
    const bool recovered = wait_condition(std::chrono::milliseconds(2000), [&] {
        return audio.stream_reopen_count() >= 2;
    });
    std::printf("[test_render_error_recovery] stream recovered: %d (count=%u)\n",
                recovered ? 1 : 0, audio.stream_reopen_count());
    assert(recovered);

    // Push new event and verify it is consumed and voiced
    assert(transport.try_push({1, takt::KeyEventKind::Down, 2}));
    const bool consumed_after_recovery = wait_condition(std::chrono::milliseconds(1000), [&] {
        return audio.counters().consumed_total.load() >= 2;
    });
    assert(consumed_after_recovery);
    assert(audio.counters().voices_started.load() >= 2);

    audio.stop();
    assert(!audio.is_thread_alive());
    std::printf("[test_render_error_recovery] passed\n");
}

void test_reopen_error_recovery_and_transport_drain() {
    std::printf("[test_reopen_error_recovery_and_transport_drain] starting\n");
    takt::KeyEventTransport transport;
    takt::AudioBoundary audio(make_test_bank());

    const auto start_result = audio.start(transport);
    assert(start_result.has_value());
    assert(audio.is_thread_alive());

    // Inject reopen failure with non-retryable error
    std::printf("[test_reopen_error_recovery_and_transport_drain] injecting AUDCLNT_E_ENDPOINT_CREATE_FAILED\n");
    audio.set_open_stream_error_for_test(AUDCLNT_E_ENDPOINT_CREATE_FAILED);
    audio.trigger_device_change_for_test();

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Audio thread must not terminate on reopen failure
    const bool alive_during_reopen_fail = audio.is_thread_alive();
    std::printf("[test_reopen_error_recovery_and_transport_drain] audio thread alive: %d\n",
                alive_during_reopen_fail ? 1 : 0);
    assert(alive_during_reopen_fail);

    // Push events while disconnected: must not wedge transport
    for (int i = 0; i < 50; ++i) {
        transport.try_push({1, takt::KeyEventKind::Down, static_cast<uint64_t>(100 + i)});
    }

    // Verify swap_bank is responsive during disconnect and does not stall for 500ms
    const auto t_swap_start = std::chrono::steady_clock::now();
    audio.swap_bank(std::make_unique<takt::SoundBank>(make_test_bank(0.5f)));
    const auto swap_elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t_swap_start).count();
    std::printf("[test_reopen_error_recovery_and_transport_drain] swap_bank elapsed: %lld ms\n",
                static_cast<long long>(swap_elapsed));
    assert(swap_elapsed < 400);

    // Clear error and allow stream to recover
    audio.set_open_stream_error_for_test(0); // S_OK
    audio.trigger_device_change_for_test();

    const bool recovered = wait_condition(std::chrono::milliseconds(2000), [&] {
        return audio.stream_reopen_count() >= 2;
    });
    std::printf("[test_reopen_error_recovery_and_transport_drain] recovered: %d (count=%u)\n",
                recovered ? 1 : 0, audio.stream_reopen_count());
    assert(recovered);
    assert(audio.is_thread_alive());

    const auto consumed_before = audio.counters().consumed_total.load();
    const auto voices_before = audio.counters().voices_started.load();

    // Push new key event
    assert(transport.try_push({1, takt::KeyEventKind::Down, 1000}));
    const bool consumed_after = wait_condition(std::chrono::milliseconds(1000), [&] {
        return audio.counters().consumed_total.load() > consumed_before;
    });
    assert(consumed_after);
    assert(audio.counters().voices_started.load() > voices_before);

    audio.stop();
    assert(!audio.is_thread_alive());
    std::printf("[test_reopen_error_recovery_and_transport_drain] passed\n");
}

} // namespace

int main() {
    test_render_error_recovery();
    test_reopen_error_recovery_and_transport_drain();
    std::printf("audio_boundary_win_test: ALL TESTS PASSED\n");
    return 0;
}
