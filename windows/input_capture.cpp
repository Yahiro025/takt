#include "input_capture.hpp"

#include "scancode_map.hpp"

#include <chrono>
#include <cstdint>
#include <future>
#include <optional>
#include <system_error>
#include <utility>

#include <wtsapi32.h>

namespace takt {
namespace {

constexpr const wchar_t* kWindowClassName = L"TaktRawInput";

std::string win32_error(DWORD code) {
    return std::system_category().message(static_cast<int>(code));
}

uint64_t steady_now_ns() noexcept {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

} // namespace

InputCapture::~InputCapture() { stop(); }

bool InputCapture::connected() const noexcept { return connected_.load(std::memory_order_relaxed); }

void InputCapture::set_visualizer_transport(KeyEventTransport* transport) noexcept {
    viz_transport_.store(transport, std::memory_order_release);
}

std::expected<void, std::string> InputCapture::start(KeyEventTransport& transport) {
    if (thread_.joinable()) return std::unexpected("input capture already started; stop it first");

    std::promise<std::expected<void, std::string>> ready;
    std::future<std::expected<void, std::string>> ready_future = ready.get_future();
    thread_ = std::jthread([this, &transport, ready = std::move(ready)](std::stop_token) mutable {
        thread_main(transport, std::move(ready));
    });

    auto result = ready_future.get();
    if (!result) thread_.join(); // the thread has already returned on failure
    return result;
}

void InputCapture::stop() {
    if (thread_.joinable()) {
        if (hwnd_) PostMessageW(hwnd_, WM_QUIT, 0, 0);
        thread_.join();
    }
    connected_.store(false, std::memory_order_relaxed);
    transport_ = nullptr;
    hwnd_ = nullptr;
}

void InputCapture::thread_main(KeyEventTransport& transport, std::promise<std::expected<void, std::string>> ready) {
    const HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSW wc{};
    wc.lpfnWndProc = &InputCapture::wnd_proc;
    wc.hInstance = instance;
    wc.lpszClassName = kWindowClassName;
    if (!RegisterClassW(&wc)) {
        ready.set_value(std::unexpected("input capture: RegisterClassW failed: " + win32_error(GetLastError())));
        return;
    }

    HWND hwnd = CreateWindowExW(0, kWindowClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, this);
    if (!hwnd) {
        const std::string error = "input capture: window creation failed: " + win32_error(GetLastError());
        UnregisterClassW(kWindowClassName, instance);
        ready.set_value(std::unexpected(error));
        return;
    }

    RAWINPUTDEVICE devices[2]{};
    devices[0].usUsagePage = 0x01; // generic desktop
    devices[0].usUsage = 0x06;     // keyboard
    devices[1].usUsagePage = 0x01;
    devices[1].usUsage = 0x02;     // mouse
    for (RAWINPUTDEVICE& device : devices) {
        device.dwFlags = RIDEV_INPUTSINK | RIDEV_DEVNOTIFY;
        device.hwndTarget = hwnd;
    }
    if (!RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE))) {
        const std::string error = "input capture: RegisterRawInputDevices failed: " + win32_error(GetLastError());
        DestroyWindow(hwnd);
        UnregisterClassW(kWindowClassName, instance);
        ready.set_value(std::unexpected(error));
        return;
    }
    if (!WTSRegisterSessionNotification(hwnd, NOTIFY_FOR_THIS_SESSION)) {
        const std::string error =
            "input capture: WTSRegisterSessionNotification failed: " + win32_error(GetLastError());
        DestroyWindow(hwnd);
        UnregisterClassW(kWindowClassName, instance);
        ready.set_value(std::unexpected(error));
        return;
    }

    hwnd_ = hwnd;
    transport_ = &transport;
    held_.clear(); // a restarted capture must not inherit stale held keys
    connected_.store(true, std::memory_order_relaxed);
    ready.set_value({});

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    WTSUnRegisterSessionNotification(hwnd);
    DestroyWindow(hwnd);
    UnregisterClassW(kWindowClassName, instance);
    connected_.store(false, std::memory_order_relaxed);
}

void InputCapture::handle_input(HRAWINPUT handle) {
    RAWINPUT raw{};
    UINT size = sizeof(raw);
    // The documented failure check: a too-small buffer returns (UINT)-1.
    // The return value on success is not comparable to the updated size.
    if (GetRawInputData(handle, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1)) return;

    if (raw.header.dwType == RIM_TYPEKEYBOARD) {
        const RAWKEYBOARD& keyboard = raw.data.keyboard;
        // Pause's E1 sequence: the 0x1D record duplicates the 0x45 one.
        if ((keyboard.Flags & RI_KEY_E1) && keyboard.MakeCode == 0x1D) return;

        std::optional<uint16_t> code;
        if (keyboard.VKey == VK_PAUSE) {
            code = KEY_PAUSE;
        } else {
            code = to_input_code(keyboard.MakeCode, (keyboard.Flags & RI_KEY_E0) != 0);
        }
        if (!code) return;

        const HeldKey key{raw.header.hDevice, *code};
        if (keyboard.Flags & RI_KEY_BREAK) {
            held_.erase(key);
            emit(*code, KeyEventKind::Up);
        } else if (held_.insert(key).second) {
            emit(*code, KeyEventKind::Down);
        } else {
            emit(*code, KeyEventKind::Repeat);
        }
    } else if (raw.header.dwType == RIM_TYPEMOUSE) {
        const USHORT flags = raw.data.mouse.usButtonFlags;
        if (flags & RI_MOUSE_LEFT_BUTTON_DOWN) emit(BTN_LEFT, KeyEventKind::Down);
        if (flags & RI_MOUSE_LEFT_BUTTON_UP) emit(BTN_LEFT, KeyEventKind::Up);
        if (flags & RI_MOUSE_RIGHT_BUTTON_DOWN) emit(BTN_RIGHT, KeyEventKind::Down);
        if (flags & RI_MOUSE_RIGHT_BUTTON_UP) emit(BTN_RIGHT, KeyEventKind::Up);
        if (flags & RI_MOUSE_MIDDLE_BUTTON_DOWN) emit(BTN_MIDDLE, KeyEventKind::Down);
        if (flags & RI_MOUSE_MIDDLE_BUTTON_UP) emit(BTN_MIDDLE, KeyEventKind::Up);
    }
}

void InputCapture::emit(uint16_t code, KeyEventKind kind) {
    const KeyEvent event{code, kind, steady_now_ns()};
    transport_->try_push(event);
    if (KeyEventTransport* viz = viz_transport_.load(std::memory_order_acquire);
        viz && kind != KeyEventKind::Repeat && code < kKeyboardCodeLimit) {
        viz->try_push(event);
    }
}

LRESULT CALLBACK InputCapture::wnd_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    InputCapture* self = reinterpret_cast<InputCapture*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        self = static_cast<InputCapture*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self) return DefWindowProcW(hwnd, message, wparam, lparam);

    switch (message) {
        case WM_INPUT:
            self->handle_input(reinterpret_cast<HRAWINPUT>(lparam));
            return 0;
        case WM_INPUT_DEVICE_CHANGE:
            if (wparam == GIDC_REMOVAL) {
                const HANDLE device = reinterpret_cast<HANDLE>(lparam);
                std::erase_if(self->held_, [device](const HeldKey& key) { return key.device == device; });
            }
            return 0;
        case WM_WTSSESSION_CHANGE:
            if (wparam == WTS_SESSION_LOCK || wparam == WTS_SESSION_UNLOCK) self->held_.clear();
            return 0;
        default:
            return DefWindowProcW(hwnd, message, wparam, lparam);
    }
}

} // namespace takt
