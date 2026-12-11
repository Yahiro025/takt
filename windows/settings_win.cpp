#include "settings.hpp"
#include "win_env.hpp"
#include "visualizer_wire.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <system_error>
#include <utility>

#include <windows.h>

namespace takt {
namespace {

std::string trim(const std::string& s) {
    auto not_space = [](unsigned char c) { return !std::isspace(c); };
    auto begin = std::find_if(s.begin(), s.end(), not_space);
    auto end = std::find_if(s.rbegin(), s.rend(), not_space).base();
    return begin < end ? std::string(begin, end) : std::string();
}

bool has_control_char(const std::string& s) {
    return std::any_of(s.begin(), s.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; });
}

bool parse_bool(const std::string& v, bool& out) {
    if (v == "true") { out = true; return true; }
    if (v == "false") { out = false; return true; }
    return false;
}

// Locale-independent (unlike strtof, which reads the "C" library's current
// locale for the decimal point). Accepts anything from_chars accepts,
// including "nan"/"inf" (finiteness is checked by the caller, since "parsed
// but non-finite" and "didn't parse" get different warnings).
bool parse_float(const std::string& v, float& out) {
    if (v.empty()) return false;
    const auto result = std::from_chars(v.data(), v.data() + v.size(), out);
    return result.ec == std::errc() && result.ptr == v.data() + v.size();
}

void set_clamped_float(const std::string& key, const std::string& value, float lo, float hi, float& field,
                        std::vector<std::string>* warnings) {
    auto warn = [&](std::string msg) { if (warnings) warnings->push_back(std::move(msg)); };
    float parsed;
    if (!parse_float(value, parsed)) {
        warn("settings: '" + key + "' is not a number: " + value);
        return;
    }
    if (!std::isfinite(parsed)) {
        warn("settings: '" + key + "' must be finite: " + value);
        return;
    }
    float clamped = std::clamp(parsed, lo, hi);
    if (clamped != parsed) warn("settings: '" + key + "' out of range, clamped: " + value);
    field = clamped;
}

std::string win32_error(DWORD code) {
    return std::system_category().message(static_cast<int>(code));
}

} // namespace

std::filesystem::path default_settings_path() {
    const auto dir = win::local_app_data_dir();
    return dir ? (*dir / "settings.ini") : std::filesystem::path();
}

Settings load_settings(const std::filesystem::path& path, std::vector<std::string>* warnings) {
    Settings settings;
    auto warn = [&](std::string msg) { if (warnings) warnings->push_back(std::move(msg)); };

    errno = 0;
    std::ifstream in(path);
    if (!in) {
        const int open_errno = errno; // read before any other call can clobber it
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) {
            warn("settings: '" + path.string() + "' exists but could not be opened: " + std::strerror(open_errno));
        }
        return settings; // missing file -> defaults, no warning; unreadable file -> defaults, with a warning
    }

    std::string raw_line;
    while (std::getline(in, raw_line)) {
        const std::string line = trim(raw_line);
        if (line.empty() || line[0] == '#') continue;

        const auto eq = line.find('=');
        if (eq == std::string::npos) {
            warn("settings: malformed line (no '='): " + line);
            continue;
        }
        const std::string key = trim(line.substr(0, eq));
        const std::string value = trim(line.substr(eq + 1));

        if (key == "enabled") {
            bool b;
            if (parse_bool(value, b)) settings.enabled = b;
            else warn("settings: 'enabled' must be true/false: " + value);
        } else if (key == "volume") {
            set_clamped_float(key, value, 0.0f, 1.0f, settings.volume, warnings);
        } else if (key == "stereo_width") {
            set_clamped_float(key, value, 0.0f, 2.0f, settings.stereo_width, warnings);
        } else if (key == "tone_x") {
            set_clamped_float(key, value, -1.0f, 1.0f, settings.tone_x, warnings);
        } else if (key == "tone_y") {
            set_clamped_float(key, value, -1.0f, 1.0f, settings.tone_y, warnings);
        } else if (key == "profile") {
            if (value.size() <= 128 && !has_control_char(value)) settings.profile = value;
            else warn("settings: invalid 'profile' (too long or has control characters)");
        } else if (key == "visualizer") {
            bool b;
            if (parse_bool(value, b)) settings.visualizer = b;
            else warn("settings: 'visualizer' must be true/false: " + value);
        } else if (key == "visualizer_position") {
            if (viz::position_from_string(value)) settings.visualizer_position = value;
            else warn("settings: invalid 'visualizer_position': " + value);
        } else if (key == "visualizer_dismiss_ms") {
            int parsed = 0;
            const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
            if (result.ec != std::errc() || result.ptr != value.data() + value.size()) {
                warn("settings: 'visualizer_dismiss_ms' is not an integer: " + value);
            } else {
                const int clamped = std::clamp(parsed, static_cast<int>(viz::kMinDismissMs),
                                                static_cast<int>(viz::kMaxDismissMs));
                if (clamped != parsed) warn("settings: 'visualizer_dismiss_ms' out of range, clamped: " + value);
                settings.visualizer_dismiss_ms = static_cast<uint16_t>(clamped);
            }
        } else if (key == "visualizer_follow_speed") {
            set_clamped_float(key, value, 0.1f, 4.0f, settings.visualizer_follow_speed, warnings);
        } else {
            warn("settings: unknown key ignored: " + key);
        }
    }
    return settings;
}

std::expected<void, std::string> save_settings(const std::filesystem::path& path, const Settings& settings) {
    if (path.empty()) return std::unexpected("settings: empty settings path");

    std::filesystem::path dir = path.parent_path();
    if (dir.empty()) dir = ".";

    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return std::unexpected("settings: failed to create " + dir.string() + ": " + ec.message());

    std::ostringstream body;
    body.imbue(std::locale::classic());
    constexpr int kFloatDigits = std::numeric_limits<float>::max_digits10;
    body << "enabled = " << (settings.enabled ? "true" : "false") << "\n";
    body << "volume = " << std::setprecision(kFloatDigits) << settings.volume << "\n";
    body << "stereo_width = " << std::setprecision(kFloatDigits) << settings.stereo_width << "\n";
    body << "tone_x = " << std::setprecision(kFloatDigits) << settings.tone_x << "\n";
    body << "tone_y = " << std::setprecision(kFloatDigits) << settings.tone_y << "\n";
    body << "profile = " << settings.profile << "\n";
    body << "visualizer = " << (settings.visualizer ? "true" : "false") << "\n";
    body << "visualizer_position = " << settings.visualizer_position << "\n";
    body << "visualizer_dismiss_ms = " << settings.visualizer_dismiss_ms << "\n";
    body << "visualizer_follow_speed = " << std::setprecision(kFloatDigits) << settings.visualizer_follow_speed << "\n";
    const std::string content = body.str();

    const std::filesystem::path tmp =
        dir / (path.filename().wstring() + L".tmp-" + std::to_wstring(GetCurrentProcessId()));

    auto fail = [&](std::string message) -> std::expected<void, std::string> {
        DeleteFileW(tmp.c_str());
        return std::unexpected(std::move(message));
    };

    const HANDLE file =
        CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD code = GetLastError();
        return fail("settings: create failed for " + tmp.string() + ": " + win32_error(code));
    }

    const char* data = content.data();
    std::size_t remaining = content.size();
    while (remaining > 0) {
        const DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(remaining, 1u << 30));
        DWORD written = 0;
        if (!WriteFile(file, data, chunk, &written, nullptr) || written == 0) {
            const DWORD code = GetLastError();
            CloseHandle(file);
            return fail("settings: write failed: " + win32_error(code));
        }
        data += written;
        remaining -= written;
    }

    if (!FlushFileBuffers(file)) {
        const DWORD code = GetLastError();
        CloseHandle(file);
        return fail("settings: flush failed: " + win32_error(code));
    }
    if (!CloseHandle(file)) return fail("settings: close failed: " + win32_error(GetLastError()));

    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        return fail("settings: rename failed: " + win32_error(GetLastError()));
    }
    return {};
}

} // namespace takt
