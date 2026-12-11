#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#ifdef SW_MAX
#undef SW_MAX
#endif

#include "tray_win.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <mutex>
#include <new>
#include <future>
#include <iterator>
#include <optional>
#include <system_error>
#include <string_view>
#include <thread>
#include <utility>

namespace takt {
namespace {

constexpr float kPresetEpsilon = 0.025f;
constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kTrayUpdateMessage = WM_APP + 2;
constexpr UINT kTrayIconId = 1;
constexpr wchar_t kTrayWindowClass[] = L"TaktTrayIconWindow";
constexpr const char* kFetchHintLabel = "More sounds: run takt-fetch-packs";

bool near_preset(float value, float target) { return std::fabs(value - target) <= kPresetEpsilon; }

MenuItem make_radio(int32_t id, std::string label, bool checked) {
    MenuItem item;
    item.id = id;
    item.label = std::move(label);
    item.kind = MenuItem::Kind::Radio;
    item.checked = checked;
    return item;
}

std::string percent_label(std::string_view prefix, float fraction) {
    char buffer[48];
    std::snprintf(buffer, sizeof buffer, "%.*s: %d%%", static_cast<int>(prefix.size()), prefix.data(),
                  static_cast<int>(fraction * 100.0f + 0.5f));
    return buffer;
}

std::string brand_of(const std::string& name) {
    const auto space = name.find(' ');
    return space == std::string::npos ? name : name.substr(0, space);
}

MenuItem make_header(int32_t id, std::string label) {
    MenuItem item;
    item.id = id;
    item.label = std::move(label);
    item.enabled = false;
    return item;
}

std::wstring to_wide(const std::string& text) {
    if (text.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                            static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()),
                        result.data(), length);
    return result;
}

std::string win32_error(DWORD error) {
    return std::system_category().message(static_cast<int>(error));
}

} // namespace

std::vector<MenuItem> build_tray_menu(const TrayMenuState& state) {
    MenuItem sound_on;
    sound_on.id = kTrayIdSoundOn;
    sound_on.label = "Sound on";
    sound_on.kind = MenuItem::Kind::Checkmark;
    sound_on.checked = state.enabled;

    MenuItem volume_menu;
    volume_menu.id = kTrayIdVolumeMenu;
    volume_menu.label = percent_label("Volume", state.volume);
    volume_menu.children = {
        make_radio(kTrayIdVolume25, "25%", near_preset(state.volume, 0.25f)),
        make_radio(kTrayIdVolume50, "50%", near_preset(state.volume, 0.50f)),
        make_radio(kTrayIdVolume75, "75%", near_preset(state.volume, 0.75f)),
        make_radio(kTrayIdVolume100, "100%", near_preset(state.volume, 1.00f)),
    };

    MenuItem width_menu;
    width_menu.id = kTrayIdWidthMenu;
    width_menu.label = percent_label("Stereo width", state.stereo_width);
    width_menu.children = {
        make_radio(kTrayIdWidthMono, "Mono 0%", near_preset(state.stereo_width, 0.0f)),
        make_radio(kTrayIdWidthNarrow, "Narrow 50%", near_preset(state.stereo_width, 0.5f)),
        make_radio(kTrayIdWidthNormal, "Normal 100%", near_preset(state.stereo_width, 1.0f)),
        make_radio(kTrayIdWidthWide, "Wide 150%", near_preset(state.stereo_width, 1.5f)),
        make_radio(kTrayIdWidthExtraWide, "Extra wide 200%", near_preset(state.stereo_width, 2.0f)),
    };

    MenuItem switch_menu;
    switch_menu.id = kTrayIdSwitchMenu;
    std::string current_name = state.current_profile;
    struct IndexedPack { std::size_t index; const PackInfo* pack; };
    std::optional<IndexedPack> default_entry;
    std::map<std::string, std::vector<IndexedPack>> by_brand;
    for (std::size_t i = 0; i < state.profiles.size(); ++i) {
        const PackInfo& pack = state.profiles[i];
        if (pack.id == state.current_profile) current_name = pack.id == "default" ? "Default (built-in)" : pack.name;
        if (pack.id == "default") default_entry = IndexedPack{i, &pack};
        else by_brand[brand_of(pack.name)].push_back(IndexedPack{i, &pack});
    }
    switch_menu.label = "Switches: " + current_name;
    auto push_radio = [&](const IndexedPack& pack) {
        switch_menu.children.push_back(make_radio(kTrayIdProfileBase + static_cast<int32_t>(pack.index),
                                                  pack.pack->name, pack.pack->id == state.current_profile));
    };
    auto by_name = [](const IndexedPack& left, const IndexedPack& right) {
        return left.pack->name < right.pack->name;
    };
    if (default_entry) push_radio(*default_entry);
    int32_t next_header_id = kTrayIdBrandHeaderBase;
    std::vector<IndexedPack> other_singles;
    for (auto& [brand, packs] : by_brand) {
        if (packs.size() < 2) {
            other_singles.push_back(packs.front());
            continue;
        }
        std::sort(packs.begin(), packs.end(), by_name);
        switch_menu.children.push_back(make_header(next_header_id++, brand));
        for (const auto& pack : packs) push_radio(pack);
    }
    if (!other_singles.empty()) {
        std::sort(other_singles.begin(), other_singles.end(), by_name);
        switch_menu.children.push_back(make_header(next_header_id++, "Other"));
        for (const auto& pack : other_singles) push_radio(pack);
    }
    if (state.profiles.size() <= 1) {
        MenuItem hint;
        hint.id = kTrayIdFetchHint;
        hint.label = kFetchHintLabel;
        hint.enabled = false;
        switch_menu.children.push_back(std::move(hint));
    }

    MenuItem visualizer;
    visualizer.id = kTrayIdVisualizer;
    visualizer.label = "Visualizer";
    visualizer.kind = MenuItem::Kind::Checkmark;
    visualizer.checked = state.visualizer_enabled;

    MenuItem position_menu;
    position_menu.id = kTrayIdVisualizerPositionMenu;
    position_menu.label = "Position";
    auto position = [&](int32_t id, const char* label, const char* value) {
        return make_radio(id, label, state.visualizer_position == value);
    };
    position_menu.children = {
        position(kTrayIdVisualizerPosTopLeft, "Top left", "top-left"),
        position(kTrayIdVisualizerPosTopCenter, "Top center", "top-center"),
        position(kTrayIdVisualizerPosTopRight, "Top right", "top-right"),
        position(kTrayIdVisualizerPosBottomLeft, "Bottom left", "bottom-left"),
        position(kTrayIdVisualizerPosBottomCenter, "Bottom center", "bottom-center"),
        position(kTrayIdVisualizerPosBottomRight, "Bottom right", "bottom-right"),
        position(kTrayIdVisualizerPosFollowCursor, "Follow cursor", "follow-cursor"),
    };

    MenuItem separator;
    separator.id = kTrayIdSeparator;
    separator.kind = MenuItem::Kind::Separator;
    MenuItem settings;
    settings.id = kTrayIdSettings;
    settings.label = "Settings…";
    MenuItem quit;
    quit.id = kTrayIdQuit;
    quit.label = "Quit";
    return {sound_on, volume_menu, switch_menu, width_menu, visualizer, position_menu, separator, settings, quit};
}

void dispatch_tray_menu_click(int32_t id, const std::vector<PackInfo>& profiles, const TrayActions& actions) {
    switch (id) {
        case kTrayIdSoundOn: if (actions.toggle_enabled) actions.toggle_enabled(); return;
        case kTrayIdVolume25: if (actions.set_volume) actions.set_volume(0.25f); return;
        case kTrayIdVolume50: if (actions.set_volume) actions.set_volume(0.50f); return;
        case kTrayIdVolume75: if (actions.set_volume) actions.set_volume(0.75f); return;
        case kTrayIdVolume100: if (actions.set_volume) actions.set_volume(1.00f); return;
        case kTrayIdWidthMono: if (actions.set_stereo_width) actions.set_stereo_width(0.0f); return;
        case kTrayIdWidthNarrow: if (actions.set_stereo_width) actions.set_stereo_width(0.5f); return;
        case kTrayIdWidthNormal: if (actions.set_stereo_width) actions.set_stereo_width(1.0f); return;
        case kTrayIdWidthWide: if (actions.set_stereo_width) actions.set_stereo_width(1.5f); return;
        case kTrayIdWidthExtraWide: if (actions.set_stereo_width) actions.set_stereo_width(2.0f); return;
        case kTrayIdVisualizer: if (actions.toggle_visualizer) actions.toggle_visualizer(); return;
        case kTrayIdVisualizerPosTopLeft:
            if (actions.set_visualizer_position) { actions.set_visualizer_position("top-left"); }
            return;
        case kTrayIdVisualizerPosTopCenter:
            if (actions.set_visualizer_position) { actions.set_visualizer_position("top-center"); }
            return;
        case kTrayIdVisualizerPosTopRight:
            if (actions.set_visualizer_position) { actions.set_visualizer_position("top-right"); }
            return;
        case kTrayIdVisualizerPosBottomLeft:
            if (actions.set_visualizer_position) { actions.set_visualizer_position("bottom-left"); }
            return;
        case kTrayIdVisualizerPosBottomCenter:
            if (actions.set_visualizer_position) { actions.set_visualizer_position("bottom-center"); }
            return;
        case kTrayIdVisualizerPosBottomRight:
            if (actions.set_visualizer_position) { actions.set_visualizer_position("bottom-right"); }
            return;
        case kTrayIdVisualizerPosFollowCursor:
            if (actions.set_visualizer_position) { actions.set_visualizer_position("follow-cursor"); }
            return;
        case kTrayIdSettings: if (actions.open_settings) actions.open_settings(); return;
        case kTrayIdQuit: if (actions.quit) actions.quit(); return;
        default: break;
    }
    if (id >= kTrayIdProfileBase) {
        const std::size_t index = static_cast<std::size_t>(id - kTrayIdProfileBase);
        if (index < profiles.size() && actions.set_profile) actions.set_profile(profiles[index].id);
    }
}

struct TrayWin::Impl {
    struct Click {
        int32_t id;
        std::vector<PackInfo> profiles;
        TrayActions actions;
        std::function<void()> on_change;
    };

    struct InvokeClick {
        Click click;
        GMainContext* context;
        ~InvokeClick() { g_main_context_unref(context); }
    };

    std::mutex mutex;
    TrayMenuState state;
    TrayActions actions;
    std::function<void()> on_change;
    GMainContext* context;
    std::thread thread;
    HWND hwnd = nullptr;
    bool started = false;
    UINT taskbar_created = 0;

    Impl(TrayMenuState initial_state, TrayActions tray_actions, std::function<void()> changed, GMainContext* main_context)
        : state(std::move(initial_state)), actions(std::move(tray_actions)), on_change(std::move(changed)),
          context(g_main_context_ref(main_context ? main_context : g_main_context_default())) {}

    ~Impl() {
        stop();
        g_main_context_unref(context);
    }

    static void destroy_invoke(gpointer data) { delete static_cast<InvokeClick*>(data); }
    static void destroy_click(gpointer data) { delete static_cast<Click*>(data); }

    static gboolean dispatch_click(gpointer data) {
        auto* click = static_cast<Click*>(data);
        try {
            dispatch_tray_menu_click(click->id, click->profiles, click->actions);
            if (click->on_change) click->on_change();
        } catch (...) {
        }
        return G_SOURCE_REMOVE;
    }

    static gboolean queue_click(gpointer data) {
        auto* task = static_cast<InvokeClick*>(data);
        GSource* source = g_idle_source_new();
        if (!source) return G_SOURCE_REMOVE;
        auto* click = new (std::nothrow) Click(std::move(task->click));
        if (!click) {
            g_source_unref(source);
            return G_SOURCE_REMOVE;
        }
        g_source_set_callback(source, dispatch_click, click, destroy_click);
        g_source_attach(source, task->context);
        g_source_unref(source);
        return G_SOURCE_REMOVE;
    }

    void post_click(int32_t id, std::vector<PackInfo> profiles) noexcept {
        try {
            auto* task = new (std::nothrow) InvokeClick{{id, std::move(profiles), actions, on_change},
                                                        g_main_context_ref(context)};
            if (!task) return;
            // g_main_context_invoke may run inline; the idle source forces actions onto the loop thread.
            g_main_context_invoke_full(context, G_PRIORITY_DEFAULT, queue_click, task, destroy_invoke);
        } catch (...) {
        }
    }

    TrayMenuState snapshot() {
        std::lock_guard<std::mutex> lock(mutex);
        return state;
    }

    bool append_items(HMENU menu, const std::vector<MenuItem>& items) {
        for (const auto& item : items) {
            if (!item.visible) continue;
            if (item.kind == MenuItem::Kind::Separator) {
                if (!AppendMenuW(menu, MF_SEPARATOR, 0, nullptr)) return false;
                continue;
            }
            const std::wstring label = to_wide(item.label);
            UINT flags = MF_STRING | (item.enabled ? MF_ENABLED : MF_GRAYED);
            if (item.kind == MenuItem::Kind::Checkmark || item.kind == MenuItem::Kind::Radio) {
                flags |= item.kind == MenuItem::Kind::Radio ? MFT_RADIOCHECK : 0;
                if (item.checked) flags |= MF_CHECKED;
            }
            if (item.children.empty()) {
                if (!AppendMenuW(menu, flags, static_cast<UINT_PTR>(item.id), label.c_str())) return false;
            } else {
                HMENU submenu = CreatePopupMenu();
                if (!submenu) return false;
                if (!append_items(submenu, item.children) ||
                    !AppendMenuW(menu, flags | MF_POPUP, reinterpret_cast<UINT_PTR>(submenu), label.c_str())) {
                    DestroyMenu(submenu);
                    return false;
                }
            }
        }
        return true;
    }

    NOTIFYICONDATAW icon_data(DWORD flags) {
        NOTIFYICONDATAW data{};
        data.cbSize = sizeof(data);
        data.hWnd = hwnd;
        data.uID = kTrayIconId;
        data.uFlags = flags;
        data.uCallbackMessage = kTrayMessage;
        data.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
                                                   0, 0, LR_DEFAULTSIZE | LR_SHARED));
        const TrayMenuState current = snapshot();
        const wchar_t* tip = current.enabled ? L"TAKT — On" : L"TAKT — Off";
        lstrcpynW(data.szTip, tip, static_cast<int>(std::size(data.szTip)));
        return data;
    }

    bool add_icon() {
        auto data = icon_data(NIF_MESSAGE | NIF_ICON | NIF_TIP);
        if (!data.hIcon || !Shell_NotifyIconW(NIM_ADD, &data)) return false;
        data.uVersion = NOTIFYICON_VERSION_4;
        return Shell_NotifyIconW(NIM_SETVERSION, &data) != FALSE;
    }

    void update_icon() {
        auto data = icon_data(NIF_MESSAGE | NIF_ICON | NIF_TIP);
        Shell_NotifyIconW(NIM_MODIFY, &data);
    }

    void show_menu() {
        const TrayMenuState current = snapshot();
        HMENU menu = CreatePopupMenu();
        if (!menu) return;
        if (!append_items(menu, build_tray_menu(current))) {
            DestroyMenu(menu);
            return;
        }
        POINT point{};
        GetCursorPos(&point);
        SetForegroundWindow(hwnd);
        const UINT command = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, hwnd, nullptr);
        PostMessageW(hwnd, WM_NULL, 0, 0);
        DestroyMenu(menu);
        if (command) post_click(static_cast<int32_t>(command), current.profiles);
    }

    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
        Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
            self = static_cast<Impl*>(create->lpCreateParams);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(window, message, wparam, lparam);
        if (self->taskbar_created && message == self->taskbar_created) {
            try { self->add_icon(); } catch (...) {}
            return 0;
        }
        switch (message) {
            case kTrayMessage:
                if (HIWORD(lparam) != kTrayIconId) return 0;
                if (LOWORD(lparam) == NIN_SELECT) {
                    const TrayMenuState current = self->snapshot();
                    self->post_click(kTrayIdSoundOn, current.profiles);
                } else if (LOWORD(lparam) == WM_CONTEXTMENU) {
                    try { self->show_menu(); } catch (...) {}
                }
                return 0;
            case kTrayUpdateMessage:
                try { self->update_icon(); } catch (...) {}
                return 0;
            case WM_CLOSE:
                DestroyWindow(window);
                return 0;
            case WM_DESTROY: {
                NOTIFYICONDATAW data{};
                data.cbSize = sizeof(data);
                data.hWnd = window;
                data.uID = kTrayIconId;
                Shell_NotifyIconW(NIM_DELETE, &data);
                {
                    std::lock_guard<std::mutex> lock(self->mutex);
                    self->hwnd = nullptr;
                }
                PostQuitMessage(0);
                return 0;
            }
            default:
                return DefWindowProcW(window, message, wparam, lparam);
        }
    }

    void thread_main(std::promise<std::expected<void, std::string>> ready) {

        const HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSW window_class{};
        window_class.lpfnWndProc = &Impl::window_proc;
        window_class.hInstance = instance;
        window_class.lpszClassName = kTrayWindowClass;
        if (!RegisterClassW(&window_class)) {
            ready.set_value(std::unexpected("tray: RegisterClassW failed: " + win32_error(GetLastError())));
            return;
        }
        taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
        if (!taskbar_created) {
            const std::string error = "tray: TaskbarCreated registration failed: " + win32_error(GetLastError());
            UnregisterClassW(kTrayWindowClass, instance);
            ready.set_value(std::unexpected(error));
            return;
        }
        hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, kTrayWindowClass, L"TAKT", WS_POPUP,
                               0, 0, 0, 0, nullptr, nullptr, instance, this);
        if (!hwnd) {
            const std::string error = "tray: window creation failed: " + win32_error(GetLastError());
            UnregisterClassW(kTrayWindowClass, instance);
            ready.set_value(std::unexpected(error));
            return;
        }
        ShowWindow(hwnd, SW_HIDE);
        if (!add_icon()) {
            const std::string error = "tray: Shell_NotifyIconW(NIM_ADD) failed: " + win32_error(GetLastError());
            DestroyWindow(hwnd);
            UnregisterClassW(kTrayWindowClass, instance);
            ready.set_value(std::unexpected(error));
            return;
        }
        ready.set_value({});

        MSG message{};
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        UnregisterClassW(kTrayWindowClass, instance);
    }

    std::expected<void, std::string> start() noexcept {
        if (started) return std::unexpected("tray already started");
        try {
            std::promise<std::expected<void, std::string>> ready;
            auto result = ready.get_future();
            thread = std::thread([this, ready = std::move(ready)]() mutable { thread_main(std::move(ready)); });
            auto status = result.get();
            if (!status) {
                if (thread.joinable()) thread.join();
                return status;
            }
            started = true;
            return {};
        } catch (const std::exception& error) {
            if (thread.joinable()) thread.join();
            return std::unexpected(error.what());
        } catch (...) {
            if (thread.joinable()) thread.join();
            return std::unexpected("could not start tray thread");
        }
    }

    std::expected<void, std::string> update(TrayMenuState next) noexcept {
        try {
            std::lock_guard<std::mutex> lock(mutex);
            state = std::move(next);
            if (hwnd && !PostMessageW(hwnd, kTrayUpdateMessage, 0, 0))
                return std::unexpected("tray: could not post state update");
            return {};
        } catch (const std::exception& error) {
            return std::unexpected(error.what());
        } catch (...) {
            return std::unexpected("could not update tray state");
        }
    }

    std::expected<void, std::string> notify(const std::string& title, const std::string& text) noexcept {
        try {
            HWND window = nullptr;
            {
                std::lock_guard<std::mutex> lock(mutex);
                window = hwnd;
            }
            if (!window) return std::unexpected("tray: not started");
            const std::wstring wide_title = to_wide(title);
            const std::wstring wide_text = to_wide(text);
            NOTIFYICONDATAW data{};
            data.cbSize = sizeof(data);
            data.hWnd = window;
            data.uID = kTrayIconId;
            data.uFlags = NIF_INFO;
            data.dwInfoFlags = NIIF_INFO;
            lstrcpynW(data.szInfoTitle, wide_title.c_str(), static_cast<int>(std::size(data.szInfoTitle)));
            lstrcpynW(data.szInfo, wide_text.c_str(), static_cast<int>(std::size(data.szInfo)));
            if (!Shell_NotifyIconW(NIM_MODIFY, &data))
                return std::unexpected("tray: Shell_NotifyIconW(NIM_MODIFY) failed: " + win32_error(GetLastError()));
            return {};
        } catch (const std::exception& error) {
            return std::unexpected(error.what());
        } catch (...) {
            return std::unexpected("could not show a tray notification");
        }
    }

    void stop() noexcept {
        if (thread.joinable()) {
            HWND window = nullptr;
            {
                std::lock_guard<std::mutex> lock(mutex);
                window = hwnd;
            }
            if (window) PostMessageW(window, WM_CLOSE, 0, 0);
            thread.join();
        }
        started = false;
    }
};

TrayWin::TrayWin(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
TrayWin::~TrayWin() = default;

std::expected<std::unique_ptr<TrayWin>, std::string> TrayWin::create(
    TrayMenuState state, TrayActions actions, std::function<void()> on_change, GMainContext* context) noexcept {
    try {
        return std::unique_ptr<TrayWin>(new TrayWin(std::make_unique<Impl>(std::move(state), std::move(actions),
                                                                          std::move(on_change), context)));
    } catch (const std::exception& error) {
        return std::unexpected(error.what());
    } catch (...) {
        return std::unexpected("could not create tray");
    }
}

std::expected<void, std::string> TrayWin::start() noexcept { return impl_->start(); }
std::expected<void, std::string> TrayWin::update(TrayMenuState state) noexcept { return impl_->update(std::move(state)); }
std::expected<void, std::string> TrayWin::notify(const std::string& title, const std::string& text) noexcept {
    return impl_->notify(title, text);
}
void TrayWin::stop() noexcept { if (impl_) impl_->stop(); }

} // namespace takt
