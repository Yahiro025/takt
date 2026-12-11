#include "win_env.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <system_error>

#include <windows.h>
#include <shlobj.h>

namespace takt::win {
namespace {

bool set_env(const wchar_t* name, const std::wstring& value) {
    return _wputenv_s(name, value.c_str()) == 0;
}

std::expected<std::filesystem::path, std::string> local_app_data_root() {
    PWSTR raw = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &raw);
    if (FAILED(hr)) {
        return std::unexpected("takt: SHGetKnownFolderPath(LocalAppData) failed: " +
                               std::system_category().message(static_cast<int>(hr)));
    }
    const std::filesystem::path dir(raw);
    CoTaskMemFree(raw);
    return dir;
}

} // namespace

std::filesystem::path exe_dir() {
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) return {};
        if (length < buffer.size()) {
            buffer.resize(length);
            return std::filesystem::path(buffer).parent_path();
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::expected<std::filesystem::path, std::string> local_app_data_dir() {
    const auto root = local_app_data_root();
    if (!root) return std::unexpected(root.error());
    return *root / "takt";
}

std::expected<void, std::string> setup_windows_env(bool log_to_file) {
    const std::filesystem::path dir = exe_dir();
    if (dir.empty()) return std::unexpected("takt: could not determine the executable directory");

    std::error_code ec;
    std::filesystem::current_path(dir, ec);
    if (ec) {
        return std::unexpected("takt: could not set the working directory to " + dir.string() + ": " + ec.message());
    }

    if (!set_env(L"TAKT_ASSET_DIR", (dir / ".." / "share" / "takt" / "assets").wstring())) {
        return std::unexpected("takt: could not set TAKT_ASSET_DIR");
    }

    // XDG_DATA_HOME is the data root, not the takt subdirectory:
    // list_packs() joins it with "takt/packs" itself.
    const auto data_home = local_app_data_root();
    if (!data_home) return std::unexpected(data_home.error());
    if (!set_env(L"XDG_DATA_HOME", data_home->wstring())) {
        return std::unexpected("takt: could not set XDG_DATA_HOME");
    }
    // Relative on purpose: list_packs() splits XDG_DATA_DIRS on ':' and an
    // absolute Windows path's drive colon would split it apart.
    if (!set_env(L"XDG_DATA_DIRS", L"..\\share")) {
        return std::unexpected("takt: could not set XDG_DATA_DIRS");
    }

    if (log_to_file) {
        const auto log_dir = local_app_data_dir();
        if (!log_dir) return std::unexpected(log_dir.error());
        std::filesystem::create_directories(*log_dir, ec);
        if (ec) return std::unexpected("takt: could not create " + log_dir->string() + ": " + ec.message());
        const std::filesystem::path log_path = *log_dir / "takt.log";
        if (_wfreopen(log_path.c_str(), L"w", stderr) == nullptr) {
            return std::unexpected("takt: could not open " + log_path.string() + " for writing");
        }
    }
    return {};
}

} // namespace takt::win
