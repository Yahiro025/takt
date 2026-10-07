#pragma once

#include <cstdlib>
#include <string>

namespace takt::paths {

// Built-in sound asset directory (click/release WAVs baked into "default").
// $TAKT_ASSET_DIR env var wins when set -- dev iteration, and how the Arch
// package's check() points tests at the source tree before anything is
// installed -- else the compiled-in default: the source assets/ dir in a
// dev build, /usr/share/takt/assets once packaged (see CMakeLists.txt's
// TAKT_ASSET_DIR cache variable, compiled in as TAKT_ASSET_DIR_DEFAULT).
inline std::string asset_dir() {
    if (const char* env = std::getenv("TAKT_ASSET_DIR"); env && *env) return env;
    return TAKT_ASSET_DIR_DEFAULT;
}

} // namespace takt::paths
