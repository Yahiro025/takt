#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include "overlay_win.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

#include <cairo.h>

#include "visualizer/viz_dismiss.hpp"
#include "visualizer/viz_layout.hpp"
#include "visualizer/viz_position.hpp"
#include "visualizer/viz_ripple.hpp"
#include "visualizer/viz_spring.hpp"

using namespace std::chrono;

namespace takt {

namespace {

constexpr uint32_t kPanelBg = 0x1C1C1E;
constexpr uint32_t kPanelBorder = 0x3A3A3C;
constexpr uint32_t kKeycapBg = 0x2C2C2E;
constexpr uint32_t kKeycapRipple = 0x6A6A6E;
constexpr uint32_t kKeycapLit = 0xF2F2F7;
constexpr uint32_t kLegend = 0x8E8E93;
constexpr uint32_t kLegendLit = 0x1C1C1E;

constexpr int kCellPx = 18;
constexpr int kPanelPad = 10;
constexpr double kPanelRadius = 8.0;
constexpr double kKeyRadius = 3.0;
constexpr double kKeyGapPx = 2.0;
constexpr int kEaseMs = 120;
constexpr int kFadeMs = 150;
constexpr int kTickMs = 16;
constexpr double kAppearScaleFrom = 0.96;

constexpr int kShadowBlurPx = 24;
constexpr int kShadowOffsetY = 10;
constexpr double kShadowAlpha = 0.35;

constexpr double kFollowOffsetX = 12.0;
constexpr double kFollowOffsetY = 18.0;

constexpr double kMaxTiltDeg = 14.0;

constexpr double kPi = 3.141592653589793;
constexpr wchar_t kClassName[] = L"TaktOverlay";
constexpr UINT_PTR kTimerId = 1;

int panel_w() {
    return static_cast<int>(viz::kLayoutWidthUnits * kCellPx) + 2 * kPanelPad;
}

int panel_h() {
    return static_cast<int>(viz::kLayoutHeightUnits * kCellPx) + 2 * kPanelPad;
}

void set_rgb_hex(cairo_t* cr, uint32_t hex) {
    cairo_set_source_rgb(cr, ((hex >> 16) & 0xFF) / 255.0, ((hex >> 8) & 0xFF) / 255.0,
                         (hex & 0xFF) / 255.0);
}

uint32_t lerp_hex(uint32_t a, uint32_t b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    auto lerp8 = [t](uint32_t av, uint32_t bv) -> uint32_t {
        return static_cast<uint32_t>(av + (static_cast<double>(bv) - av) * t + 0.5);
    };
    const uint32_t ar = (a >> 16) & 0xFF, ag = (a >> 8) & 0xFF, ab = a & 0xFF;
    const uint32_t br = (b >> 16) & 0xFF, bg = (b >> 8) & 0xFF, bb = b & 0xFF;
    return (lerp8(ar, br) << 16) | (lerp8(ag, bg) << 8) | lerp8(ab, bb);
}

struct KeyVisual {
    bool pressed = false;
    steady_clock::time_point released_at{};
    bool has_released_at = false;
};

double highlight_factor(const KeyVisual& v, steady_clock::time_point now) {
    if (v.pressed) return 1.0;
    if (!v.has_released_at) return 0.0;
    const double elapsed_ms = duration_cast<duration<double, std::milli>>(now - v.released_at).count();
    if (elapsed_ms >= kEaseMs) return 0.0;
    return 1.0 - elapsed_ms / kEaseMs;
}

double appear_scale(double fade) {
    return kAppearScaleFrom + (1.0 - kAppearScaleFrom) * fade;
}

void rounded_rect(cairo_t* cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -kPi / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, kPi / 2);
    cairo_arc(cr, x + r, y + h - r, r, kPi / 2, kPi);
    cairo_arc(cr, x + r, y + r, r, kPi, 3 * kPi / 2);
    cairo_close_path(cr);
}

void draw_glyph(cairo_t* cr, viz::Glyph glyph, double x, double y, double w, double h, uint32_t color) {
    const double cx = x + w / 2.0, cy = y + h / 2.0;
    set_rgb_hex(cr, color);
    if (glyph == viz::Glyph::Backspace) {
        const double gw = std::min(w, h) * 1.1, gh = std::min(w, h) * 0.62;
        const double left = cx - gw / 2.0, right = cx + gw / 2.0;
        const double top = cy - gh / 2.0, bottom = cy + gh / 2.0;
        const double notch = gh / 2.0;
        cairo_move_to(cr, left, cy);
        cairo_line_to(cr, left + notch, top);
        cairo_line_to(cr, right, top);
        cairo_line_to(cr, right, bottom);
        cairo_line_to(cr, left + notch, bottom);
        cairo_close_path(cr);
        cairo_fill(cr);
    } else if (glyph == viz::Glyph::ArrowLeft || glyph == viz::Glyph::ArrowRight) {
        const double tw = std::min(w, h) * 0.55, th = std::min(w, h) * 0.65;
        const double dir = glyph == viz::Glyph::ArrowLeft ? -1.0 : 1.0;
        cairo_move_to(cr, cx - dir * tw / 2.0, cy - th / 2.0);
        cairo_line_to(cr, cx - dir * tw / 2.0, cy + th / 2.0);
        cairo_line_to(cr, cx + dir * tw / 2.0, cy);
        cairo_close_path(cr);
        cairo_fill(cr);
    }
}

void box_blur_shadow(unsigned char* data, int w, int h, int stride, int radius) {
    std::vector<unsigned char> tmp(static_cast<size_t>(w) * h);
    auto alpha_at = [&](int x, int y) {
        x = std::clamp(x, 0, w - 1);
        y = std::clamp(y, 0, h - 1);
        return data[y * stride + x * 4 + 3];
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int k = -radius; k <= radius; ++k) sum += alpha_at(x + k, y);
            tmp[static_cast<size_t>(y) * w + x] = static_cast<unsigned char>(sum / (2 * radius + 1));
        }
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int k = -radius; k <= radius; ++k) {
                const int yy = std::clamp(y + k, 0, h - 1);
                sum += tmp[static_cast<size_t>(yy) * w + x];
            }
            unsigned char* px = data + y * stride + x * 4;
            px[0] = px[1] = px[2] = 0;
            px[3] = static_cast<unsigned char>(sum / (2 * radius + 1));
        }
    }
}

int CALLBACK enum_font_proc(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lparam) {
    *static_cast<bool*>(reinterpret_cast<void*>(lparam)) = true;
    return 0;
}

bool font_available(const wchar_t* face) {
    HDC dc = GetDC(nullptr);
    if (!dc) return false;
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy_s(lf.lfFaceName, LF_FACESIZE, face, _TRUNCATE);
    bool found = false;
    EnumFontFamiliesExW(dc, &lf, enum_font_proc, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, dc);
    return found;
}

} // namespace

struct OverlayWin::State {
    KeyEventTransport* transport = nullptr;
    const std::atomic<viz::Position>* position = nullptr;
    const std::atomic<uint16_t>* dismiss_ms = nullptr;
    HWND hwnd = nullptr;
    bool use_inter = false;

    HDC memdc = nullptr;
    HBITMAP hbmp = nullptr;
    HGDIOBJ old_bmp = nullptr;
    void* bits = nullptr;
    int dib_w = 0;
    int dib_h = 0;

    cairo_surface_t* shadow = nullptr;
    int shadow_pw = 0;
    int shadow_ph = 0;
    int shadow_blur = 0;

    viz::DismissTimer dismiss{std::chrono::milliseconds(viz::kDefaultDismissMs)};
    std::unordered_map<uint16_t, KeyVisual> visuals;
    viz::RippleEffect ripples;
    viz::Spring1D spring_x{25.0};
    viz::Spring1D spring_y{25.0};
    double win_x = 0.0;
    double win_y = 0.0;
    double tilt_rx = 0.0;
    double tilt_ry = 0.0;
    bool shown = false;
    bool has_pos = false;
    bool need_snap = false;
    steady_clock::time_point shown_since{};
    steady_clock::time_point hidden_since{steady_clock::now()};
    steady_clock::time_point last_tick{steady_clock::now()};
    UINT_PTR timer = 0;

    double fade(steady_clock::time_point now) const {
        if (shown) {
            const double e = duration_cast<duration<double, std::milli>>(now - shown_since).count();
            return e >= kFadeMs ? 1.0 : e / kFadeMs;
        }
        const double e = duration_cast<duration<double, std::milli>>(now - hidden_since).count();
        return e >= kFadeMs ? 0.0 : 1.0 - e / kFadeMs;
    }

    double dpi_scale() const {
        UINT dpi = 96;
        if (hwnd) {
            UINT d = GetDpiForWindow(hwnd);
            if (d != 0) dpi = d;
        }
        return static_cast<double>(dpi) / 96.0;
    }

    bool ensure_dib(int w, int h) {
        if (w == dib_w && h == dib_h && hbmp) return true;
        if (hbmp) {
            if (memdc && old_bmp) SelectObject(memdc, old_bmp);
            DeleteObject(hbmp);
            hbmp = nullptr;
            old_bmp = nullptr;
            bits = nullptr;
        }
        if (!memdc) {
            memdc = CreateCompatibleDC(nullptr);
            if (!memdc) return false;
        }
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        hbmp = CreateDIBSection(memdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!hbmp) return false;
        old_bmp = SelectObject(memdc, hbmp);
        dib_w = w;
        dib_h = h;
        return true;
    }

    bool ensure_shadow(int pw, int ph, double scale) {
        int blur = std::max(1, static_cast<int>(kShadowBlurPx * scale));
        if (shadow && pw == shadow_pw && ph == shadow_ph && blur == shadow_blur) return true;
        if (shadow) {
            cairo_surface_destroy(shadow);
            shadow = nullptr;
        }
        const int w = pw + 2 * blur;
        const int h = ph + 2 * blur;
        shadow = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
        if (cairo_surface_status(shadow) != CAIRO_STATUS_SUCCESS) {
            cairo_surface_destroy(shadow);
            shadow = nullptr;
            return false;
        }
        cairo_t* cr = cairo_create(shadow);
        cairo_set_source_rgba(cr, 0, 0, 0, kShadowAlpha);
        rounded_rect(cr, blur, blur, pw, ph, kPanelRadius * scale);
        cairo_fill(cr);
        cairo_destroy(cr);
        cairo_surface_flush(shadow);
        box_blur_shadow(cairo_image_surface_get_data(shadow), w, h,
                        cairo_image_surface_get_stride(shadow), blur);
        cairo_surface_mark_dirty(shadow);
        shadow_pw = pw;
        shadow_ph = ph;
        shadow_blur = blur;
        return true;
    }

    void render(int win_w, int win_h, double scale, double fade_now) {
        if (!ensure_dib(win_w, win_h) || !bits) return;
        memset(bits, 0, static_cast<size_t>(win_w) * win_h * 4);
        cairo_surface_t* surf = cairo_image_surface_create_for_data(
            static_cast<unsigned char*>(bits), CAIRO_FORMAT_ARGB32, win_w, win_h, win_w * 4);
        if (cairo_surface_status(surf) != CAIRO_STATUS_SUCCESS) return;
        cairo_t* cr = cairo_create(surf);

        const double pw = panel_w() * scale;
        const double ph = panel_h() * scale;
        const int pwi = static_cast<int>(std::lround(pw));
        const int phi = static_cast<int>(std::lround(ph));
        const double margin = (kShadowBlurPx + 20) * scale;
        ensure_shadow(pwi, phi, scale);
        if (shadow) {
            cairo_set_source_surface(cr, shadow, margin - shadow_blur,
                                     margin - shadow_blur + kShadowOffsetY * scale);
            cairo_paint(cr);
        }

        cairo_save(cr);
        const double cx = margin + pw / 2.0;
        const double cy = margin + ph / 2.0;
        cairo_translate(cr, cx, cy);
        const double shx = std::tan(tilt_ry * kPi / 180.0) * 0.5;
        const double shy = std::tan(tilt_rx * kPi / 180.0) * 0.5;
        const double tilt_mag = (std::fabs(tilt_rx) + std::fabs(tilt_ry)) / (2.0 * kMaxTiltDeg);
        const double sc = (1.0 - 0.02 * tilt_mag) * appear_scale(fade_now);
        cairo_matrix_t m;
        cairo_matrix_init(&m, sc, shy, shx, sc, 0, 0);
        cairo_transform(cr, &m);
        cairo_translate(cr, -cx, -cy);

        const double cell = kCellPx * scale;
        const double pad = kPanelPad * scale;
        const double gap = kKeyGapPx * scale;
        const auto now = steady_clock::now();

        set_rgb_hex(cr, kPanelBg);
        rounded_rect(cr, margin, margin, pw, ph, kPanelRadius * scale);
        cairo_fill_preserve(cr);
        set_rgb_hex(cr, kPanelBorder);
        cairo_set_line_width(cr, std::max(1.0, scale));
        cairo_stroke(cr);

        const char* face = use_inter ? "Inter" : "Segoe UI";
        for (const auto& key : viz::kLayout) {
            const double x = margin + pad + key.x * cell + gap;
            const double y = margin + pad + key.y * cell + gap;
            const double w = key.w * cell - 2 * gap;
            const double h = key.h * cell - 2 * gap;

            double f = 0.0;
            if (auto it = visuals.find(key.code); it != visuals.end()) f = highlight_factor(it->second, now);
            const double ripple_b = ripples.brightness_at(key.x + key.w / 2.0, key.y + key.h / 2.0);

            const uint32_t base = lerp_hex(kKeycapBg, kKeycapRipple, ripple_b);
            const uint32_t shade = lerp_hex(base, kKeycapLit, f);
            rounded_rect(cr, x, y, w, h, kKeyRadius * scale);
            set_rgb_hex(cr, shade);
            cairo_fill(cr);

            if (key.glyph != viz::Glyph::None) {
                draw_glyph(cr, key.glyph, x, y, w, h, lerp_hex(kLegend, kLegendLit, f));
                continue;
            }
            if (key.legend[0] == '\0') continue;
            set_rgb_hex(cr, lerp_hex(kLegend, kLegendLit, f));
            cairo_select_font_face(cr, face, CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
            cairo_set_font_size(cr, 7.0 * scale);
            cairo_text_extents_t ext;
            cairo_text_extents(cr, key.legend, &ext);
            cairo_move_to(cr, x + (w - ext.width) / 2.0 - ext.x_bearing,
                          y + (h - ext.height) / 2.0 - ext.y_bearing);
            cairo_show_text(cr, key.legend);
        }
        cairo_restore(cr);
        cairo_destroy(cr);
        cairo_surface_destroy(surf);

        POINT dst{static_cast<LONG>(std::lround(win_x)), static_cast<LONG>(std::lround(win_y))};
        SIZE size{win_w, win_h};
        POINT src{0, 0};
        BLENDFUNCTION bf{AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(std::clamp(fade_now, 0.0, 1.0) * 255)),
                         AC_SRC_ALPHA};
        HDC screen = GetDC(nullptr);
        UpdateLayeredWindow(hwnd, screen, &dst, &size, memdc, &src, 0, &bf, ULW_ALPHA);
        ReleaseDC(nullptr, screen);
    }

    bool drain_keys(steady_clock::time_point now) {
        KeyEvent ev{};
        bool had_key = false;
        while (transport->try_pop(ev)) {
            had_key = true;
            const bool down = ev.kind != KeyEventKind::Up;
            const bool repeat = ev.kind == KeyEventKind::Repeat;
            dismiss.on_key(ev.code, down, now);
            auto& v = visuals[ev.code];
            v.pressed = down;
            if (!down) {
                v.released_at = now;
                v.has_released_at = true;
            } else if (!repeat) {
                if (const viz::KeyRect* r = viz::find_key(ev.code)) {
                    ripples.trigger(r->x + r->w / 2.0, r->y + r->h / 2.0);
                }
            }
            if (!shown) {
                shown = true;
                shown_since = now;
                need_snap = true;
            }
        }
        return had_key;
    }

    void on_tick() {
        const auto now = steady_clock::now();
        const double dt_s = std::max(0.0, duration_cast<duration<double>>(now - last_tick).count());
        last_tick = now;

        dismiss.set_dismiss(milliseconds(dismiss_ms->load(std::memory_order_relaxed)));

        drain_keys(now);
        const bool wants_visible = dismiss.tick(now);
        if (wants_visible != shown) {
            shown = wants_visible;
            if (shown) {
                shown_since = now;
            } else {
                hidden_since = now;
            }
        }

        POINT cur{};
        if (!GetCursorPos(&cur)) {
            if (IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_HIDE);
            return;
        }

        const double scale = dpi_scale();
        const double pw = panel_w() * scale;
        const double ph = panel_h() * scale;
        const double margin = (kShadowBlurPx + 20) * scale;
        const int win_w = static_cast<int>(std::lround(pw + 2 * margin));
        const int win_h =
            static_cast<int>(std::lround(ph + 2 * margin + kShadowOffsetY * scale));

        HMONITOR mon = MonitorFromPoint(cur, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        RECT work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        if (GetMonitorInfoW(mon, &mi)) work = mi.rcWork;

        const viz::Position pos = position->load(std::memory_order_relaxed);
        double tx;
        double ty;
        if (pos == viz::Position::FollowCursor) {
            tx = cur.x + kFollowOffsetX * scale;
            ty = cur.y + kFollowOffsetY * scale;
            tx = std::clamp(tx, static_cast<double>(work.left),
                            static_cast<double>(std::max(work.left, work.right - win_w)));
            ty = std::clamp(ty, static_cast<double>(work.top),
                            static_cast<double>(std::max(work.top, work.bottom - win_h)));
        } else {
            const viz::Anchor a = viz::anchor_for_position(static_cast<uint8_t>(pos));
            const double m = viz::kMarginPx * scale;
            const double ww = static_cast<double>(work.right - work.left);
            if (a.halign == viz::HAlign::Left) {
                tx = work.left + m;
            } else if (a.halign == viz::HAlign::Right) {
                tx = work.right - m - win_w;
            } else {
                tx = work.left + (ww - win_w) / 2.0;
            }
            ty = (a.edge == viz::VEdge::Top) ? work.top + m : work.bottom - m - win_h;
        }

        if (!has_pos || need_snap) {
            spring_x.reset(tx);
            spring_y.reset(ty);
            win_x = tx;
            win_y = ty;
            has_pos = true;
            need_snap = false;
        } else {
            spring_x.step(tx, dt_s);
            spring_y.step(ty, dt_s);
            win_x = spring_x.value();
            win_y = spring_y.value();
        }

        if (pos == viz::Position::FollowCursor) {
            const viz::Tilt t = viz::tilt_from_velocity(spring_x.velocity(), spring_y.velocity());
            tilt_rx = t.rx_deg;
            tilt_ry = t.ry_deg;
        } else {
            tilt_rx = tilt_ry = 0.0;
        }
        ripples.tick(dt_s * 1000.0);

        bool any_easing = false;
        for (auto it = visuals.begin(); it != visuals.end();) {
            if (it->second.pressed || highlight_factor(it->second, now) > 0.0) {
                any_easing = true;
                ++it;
            } else {
                it = visuals.erase(it);
            }
        }

        const double fade_now = fade(now);
        const bool settled = std::fabs(spring_x.velocity()) < 0.5 &&
                             std::fabs(spring_y.velocity()) < 0.5 &&
                             std::fabs(win_x - tx) < 0.5 && std::fabs(win_y - ty) < 0.5;

        if (!shown && fade_now <= 0.0 && !any_easing && !ripples.any_active() && settled) {
            if (IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_HIDE);
            if (timer) {
                KillTimer(hwnd, timer);
                timer = 0;
            }
            return;
        }

        render(win_w, win_h, scale, fade_now);
        if (!IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        if (!timer) timer = SetTimer(hwnd, kTimerId, kTickMs, nullptr);
    }
};

OverlayWin::OverlayWin(KeyEventTransport& transport, const std::atomic<viz::Position>& position,
                       const std::atomic<uint16_t>& dismiss_ms)
    : st_(std::make_unique<State>()) {
    st_->transport = &transport;
    st_->position = &position;
    st_->dismiss_ms = &dismiss_ms;
}

OverlayWin::~OverlayWin() = default;

HWND OverlayWin::hwnd() const noexcept {
    return st_ ? st_->hwnd : nullptr;
}

namespace {

LRESULT CALLBACK overlay_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* self = reinterpret_cast<OverlayWin::State*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_CREATE) {
        auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
        self = static_cast<OverlayWin::State*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd = hwnd;
        return 0;
    }
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    if (msg == WM_TIMER && wp == kTimerId) {
        try {
            self->on_tick();
        } catch (...) {
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

ATOM ensure_class() {
    WNDCLASSW wc{};
    wc.lpfnWndProc = overlay_proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kClassName;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    ATOM atom = RegisterClassW(&wc);
    if (!atom && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return 0;
    return atom ? atom : 1;
}

} // namespace

std::expected<void, std::string> OverlayWin::run(std::stop_token stoken) {
    try {
        if (stoken.stop_requested()) return {};
        if (!ensure_class()) return std::unexpected("RegisterClassW for TaktOverlay failed");
        st_->use_inter = font_available(L"Inter");

        constexpr DWORD ex = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW |
                             WS_EX_NOACTIVATE | WS_EX_TOPMOST;
        HWND hwnd =
            CreateWindowExW(ex, kClassName, L"", WS_POPUP, 0, 0, 100, 100, nullptr, nullptr,
                            GetModuleHandleW(nullptr), st_.get());
        if (!hwnd) return std::unexpected("CreateWindowExW for TaktOverlay failed");
        st_->last_tick = steady_clock::now();
        st_->hidden_since = st_->last_tick;

        MSG msg{};
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
        while (!stoken.stop_requested()) {
            DWORD wait = MsgWaitForMultipleObjects(0, nullptr, FALSE, 5, QS_ALLINPUT);
            if (wait == WAIT_OBJECT_0) {
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    if (msg.message == WM_QUIT) goto done;
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
            }
            if (!st_->timer && !stoken.stop_requested()) {
                try {
                    if (st_->drain_keys(steady_clock::now()) && st_->hwnd) {
                        st_->last_tick = steady_clock::now();
                        st_->timer = SetTimer(st_->hwnd, kTimerId, kTickMs, nullptr);
                    }
                } catch (...) {
                }
            }
        }
    done:
        try {
            if (st_->timer && st_->hwnd) KillTimer(st_->hwnd, st_->timer);
            st_->timer = 0;
            if (st_->hwnd) {
                if (IsWindowVisible(st_->hwnd)) ShowWindow(st_->hwnd, SW_HIDE);
                DestroyWindow(st_->hwnd);
                st_->hwnd = nullptr;
            }
            if (st_->hbmp) {
                if (st_->memdc && st_->old_bmp) SelectObject(st_->memdc, st_->old_bmp);
                DeleteObject(st_->hbmp);
                st_->hbmp = nullptr;
                st_->old_bmp = nullptr;
                st_->bits = nullptr;
            }
            if (st_->memdc) {
                DeleteDC(st_->memdc);
                st_->memdc = nullptr;
            }
            if (st_->shadow) {
                cairo_surface_destroy(st_->shadow);
                st_->shadow = nullptr;
            }
        } catch (...) {
        }
        return {};
    } catch (const std::exception& e) {
        return std::unexpected(std::string("overlay failed: ") + e.what());
    } catch (...) {
        return std::unexpected(std::string("overlay failed"));
    }
}

} // namespace takt
