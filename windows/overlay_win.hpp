#pragma once

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <expected>
#include <memory>
#include <stop_token>
#include <string>

#include "event_transport.hpp"
#include "visualizer_wire.hpp"

namespace takt {

// In-process pop-up keyboard overlay: a click-through layered window on the
// calling thread. The thread that calls run() owns the HWND and pumps
// messages until the stop token fires; VisualizerService runs it on its
// overlay thread and feeds keys through transport().
class OverlayWin {
public:
    OverlayWin(KeyEventTransport& transport, const std::atomic<viz::Position>& position,
               const std::atomic<uint16_t>& dismiss_ms);
    ~OverlayWin();
    OverlayWin(const OverlayWin&) = delete;
    OverlayWin& operator=(const OverlayWin&) = delete;

    std::expected<void, std::string> run(std::stop_token stoken);
    HWND hwnd() const noexcept;

    struct State;

private:
    std::unique_ptr<State> st_;
};
} // namespace takt
