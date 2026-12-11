// Windows implementation of src/ui/systemctl.hpp: "Launch at Login" maps to
// the per-user HKCU Run key. The unit name the UI passes is ignored -- there
// is no systemd here. Unknown verbs do nothing.

#include "systemctl.hpp"

#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace takt::ui {
namespace {

constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kValueName = L"TAKT";

// takt-settings.exe sits next to takt.exe in the install's bin directory.
std::wstring exe_dir() {
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) return {};
        if (length < buffer.size()) {
            buffer.resize(length);
            return std::filesystem::path(buffer).parent_path().wstring();
        }
        buffer.resize(buffer.size() * 2);
    }
}

} // namespace

bool systemctl_user_is_enabled(const std::string& unit) {
    (void)unit;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return false;
    const LSTATUS status = RegQueryValueExW(key, kValueName, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

void systemctl_user_async(const std::vector<std::string>& args) {
    if (args.empty()) return;

    if (args[0] == "enable") {
        const std::wstring dir = exe_dir();
        if (dir.empty()) {
            std::fprintf(stderr, "takt-settings: could not determine the executable directory\n");
            return;
        }
        const std::wstring command = L"\"" + (std::filesystem::path(dir) / L"takt.exe").wstring() + L"\"";
        HKEY key = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
            ERROR_SUCCESS) {
            std::fprintf(stderr, "takt-settings: could not open the Run key for writing\n");
            return;
        }
        RegSetValueExW(key, kValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
                       static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(key);
    } else if (args[0] == "disable") {
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
        RegDeleteValueW(key, kValueName);
        RegCloseKey(key);
    }
}

} // namespace takt::ui
