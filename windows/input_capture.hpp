#pragma once

// Windows Raw Input keyboard + mouse capture: the in-process replacement
// for the Linux takt-inputd boundary. Same InputCapture role and transport
// contract as src/input_capture.hpp (EngineController wires both editions
// alike), but registration happens here via RIDEV_INPUTSINK, which
// delivers WM_INPUT to our own HWND_MESSAGE window including while it is
// not foreground. There is no motion tap; the overlay uses GetCursorPos.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// windows.h (SW_MAX = 11) and the Linux input-event-codes.h shim reached
// below (SW_MAX = 0x11) both define SW_MAX; drop Windows' so the shim's is
// not reported as a redefinition. This header's key path never uses it.
#undef SW_MAX

#include <atomic>
#include <cstdint>
#include <expected>
#include <functional>
#include <future>
#include <string>
#include <thread>
#include <unordered_set>

#include "event_transport.hpp"
#include "key_event.hpp"

namespace takt {

class InputCapture {
public:
    InputCapture() = default;
    ~InputCapture();

    // Not copyable: owns a running thread and the raw-input registration.
    InputCapture(const InputCapture&) = delete;
    InputCapture& operator=(const InputCapture&) = delete;

    // Synchronous: returns only once the capture thread has created its
    // window and registered raw input, or with the error that stopped it.
    // One producer only: `transport` must stay alive until stop().
    std::expected<void, std::string> start(KeyEventTransport& transport);

    // Posts WM_QUIT to the capture thread and joins it. Idempotent; also
    // called by the destructor.
    void stop();

    // True while registered and the capture thread is running.
    bool connected() const noexcept;

    // Wires (or unwires, with nullptr) the visualizer tap: like
    // src/input_capture.cpp, only non-repeat codes < kKeyboardCodeLimit
    // are pushed. Safe from any thread at any time; `transport` must
    // outlive this call being undone or this object's destruction.
    void set_visualizer_transport(KeyEventTransport* transport) noexcept;

private:
    struct HeldKey {
        void* device;
        uint16_t code;
        bool operator==(const HeldKey& other) const noexcept { return device == other.device && code == other.code; }
    };
    struct HeldKeyHash {
        std::size_t operator()(const HeldKey& key) const noexcept {
            return std::hash<void*>{}(key.device) * 31u + key.code;
        }
    };

    void thread_main(KeyEventTransport& transport, std::promise<std::expected<void, std::string>> ready);
    void handle_input(HRAWINPUT handle);
    void emit(uint16_t code, KeyEventKind kind);
    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

    KeyEventTransport* transport_ = nullptr;
    std::atomic<KeyEventTransport*> viz_transport_{nullptr};
    std::atomic<bool> connected_{false};
    HWND hwnd_ = nullptr;
    std::jthread thread_;
    std::unordered_set<HeldKey, HeldKeyHash> held_;
};

} // namespace takt
