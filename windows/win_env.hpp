#pragma once

#include <expected>
#include <filesystem>
#include <string>

namespace takt::win {

// Directory containing the running executable; empty if it cannot be
// determined.
std::filesystem::path exe_dir();

// %LOCALAPPDATA%\takt. Not created; callers create it when they write.
std::expected<std::filesystem::path, std::string> local_app_data_dir();

// Called first by every Windows main(): makes the executable's directory
// the working directory, points TAKT_ASSET_DIR / XDG_DATA_HOME /
// XDG_DATA_DIRS at the installed layout (consumed unchanged by
// src/paths.hpp and src/sound_pack.cpp's list_packs()), and, when
// log_to_file, redirects stderr to %LOCALAPPDATA%\takt\takt.log
// (truncated). On failure the caller exits 1 with a message.
std::expected<void, std::string> setup_windows_env(bool log_to_file);

} // namespace takt::win
