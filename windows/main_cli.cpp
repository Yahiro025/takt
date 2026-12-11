#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <cstdint>
#ifdef SW_MAX
#undef SW_MAX
#endif

#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "control_service.hpp"
#include "paths.hpp"
#include "sound_pack.hpp"
#include "win_env.hpp"

namespace {

std::string bus_name() {
    const char* env = std::getenv("TAKT_BUS_NAME");
    return env && *env ? env : "org.takt.Takt";
}

std::expected<void, std::string> preserve_asset_override(const std::string& value) {
    if (value.empty()) return {};
    if (_putenv_s("TAKT_ASSET_DIR", value.c_str()) != 0)
        return std::unexpected("takt: could not restore TAKT_ASSET_DIR override");
    return {};
}

std::expected<void, std::string> start_engine() {
    const auto directory = takt::win::exe_dir();
    if (directory.empty()) return std::unexpected("takt: could not determine the executable directory");
    const auto path = directory / L"takt.exe";
    const auto result = reinterpret_cast<std::intptr_t>(
        ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, directory.c_str(), SW_SHOWNORMAL));
    if (result <= 32) return std::unexpected("takt: could not launch takt.exe");
    return {};
}

void print_usage() {
    std::fprintf(stderr,
                 "usage: takt.com ctl <command> [args]\n"
                 "       takt.com --list-profiles | --check-profiles\n"
                 "       takt.com  (open the engine)\n");
}

} // namespace

int main(int argc, char** argv) try {
    const char* asset_env = std::getenv("TAKT_ASSET_DIR");
    const std::string asset_override = asset_env ? asset_env : "";
    if (auto result = takt::win::setup_windows_env(false); !result) {
        std::fprintf(stderr, "%s\n", result.error().c_str());
        return 1;
    }
    if (auto result = preserve_asset_override(asset_override); !result) {
        std::fprintf(stderr, "%s\n", result.error().c_str());
        return 1;
    }

    if (argc > 1 && std::string_view(argv[1]) == "ctl")
        return takt::run_ctl(std::vector<std::string>(argv + 2, argv + argc), bus_name());

    if (argc > 1 && std::string_view(argv[1]) == "--list-profiles") {
        for (const auto& pack : takt::list_packs())
            std::printf("%s\t%s\t%s\n", pack.id.c_str(), pack.name.c_str(), pack.dir.string().c_str());
        return 0;
    }

    if (argc > 1 && std::string_view(argv[1]) == "--check-profiles") {
        bool all_ok = true;
        for (const auto& pack : takt::list_packs()) {
            std::vector<std::string> warnings;
            auto bank = pack.id == "default" ? takt::load_default_bank(takt::paths::asset_dir())
                                               : takt::load_pack(pack.dir, &warnings);
            if (bank) {
                std::printf("ok %s\n", pack.id.c_str());
                if (!warnings.empty()) std::printf("  %zu non-fatal warning(s)\n", warnings.size());
            } else {
                std::printf("error %s\n", pack.id.c_str());
                all_ok = false;
            }
        }
        return all_ok ? 0 : 1;
    }

    if (argc == 1) {
        if (auto result = start_engine(); !result) {
            std::fprintf(stderr, "%s\n", result.error().c_str());
            return 1;
        }
        return 0;
    }

    print_usage();
    return 64;
} catch (const std::exception&) {
    std::fprintf(stderr, "takt: command failed\n");
    return 1;
} catch (...) {
    std::fprintf(stderr, "takt: unknown failure\n");
    return 1;
}
