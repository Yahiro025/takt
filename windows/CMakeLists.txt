cmake_minimum_required(VERSION 3.25)
project(takt_windows LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SNDFILE REQUIRED IMPORTED_TARGET sndfile)
pkg_check_modules(SAMPLERATE REQUIRED IMPORTED_TARGET samplerate)
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0)
pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)

find_package(nlohmann_json 3 REQUIRED)

# Resource scripts (manifest + icon) for the executables defined by the
# part cmake files below. Cache variables so each part can use them without
# repeating the paths.
set(TAKT_WIN_ENGINE_RC "${CMAKE_CURRENT_LIST_DIR}/res/takt_engine.rc" CACHE FILEPATH
    "Resource script for takt.exe (UTF-8 + PerMonitorV2 manifest, icon)")
set(TAKT_WIN_APP_RC "${CMAKE_CURRENT_LIST_DIR}/res/takt_app.rc" CACHE FILEPATH
    "Resource script for the app executables (UTF-8 manifest, icon)")

add_library(takt_win_core STATIC
    ../src/sample_mixer.cpp
    ../src/sound_pack.cpp
    leak_guard.cpp
    settings_win.cpp
    win_env.cpp
)
# compat must come first: it provides the <linux/input-event-codes.h> shim
# src/key_event.hpp and friends expect, ahead of anything else.
target_include_directories(takt_win_core PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/compat"
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/../src"
)
target_link_libraries(takt_win_core PUBLIC
    PkgConfig::SNDFILE
    PkgConfig::SAMPLERATE
    nlohmann_json::nlohmann_json
    shell32
    ole32
    psapi
    # MinGW keeps the FOLDERID_* GUID data (SHGetKnownFolderPath's input) in
    # libuuid; on MSVC it would come from shell32 alone.
    uuid
)
target_compile_options(takt_win_core PRIVATE -Wall -Wextra)

# MinGW's std::filesystem::path::c_str() is wchar_t*, but libsndfile's
# portable entry point sf_open() takes char* and is declared in extern "C"
# (so the name cannot be remapped or overloaded without breaking the
# declaration). For this one translation unit, parse sndfile.h first and
# only then rename the call site to libsndfile's official wide-path entry
# point, sf_wchar_open() (same function, exported by the UCRT64 build).
# The reused src/sound_pack.cpp itself is unchanged.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/sound_pack_sf_wide.h"
     "#include <sndfile.h>\n#define sf_open sf_wchar_open\n")
set_source_files_properties(../src/sound_pack.cpp PROPERTIES
    COMPILE_OPTIONS "-include;${CMAKE_CURRENT_BINARY_DIR}/sound_pack_sf_wide.h")

enable_testing()

function(takt_win_test name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE takt_win_core)
    target_compile_options(${name} PRIVATE -Wall -Wextra -UNDEBUG)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

# Reused Linux tests, compiled unchanged from ../tests/.
takt_win_test(event_transport_test ../tests/event_transport_test.cpp)
set_tests_properties(event_transport_test PROPERTIES TIMEOUT 60)

takt_win_test(key_event_test ../tests/key_event_test.cpp)

takt_win_test(visualizer_test ../tests/visualizer_test.cpp)

# sample_mixer_test, sound_pack_test and native_catalog_audio_policy_test
# are deliberately not registered on Windows: they rely on POSIX-only APIs
# (mkdtemp, setenv) and/or hand a wchar_t* std::filesystem::path to
# libsndfile's narrow sf_open(), so they cannot compile or run against the
# UCRT64 toolchain without editing tests/. See the WinCore slice report for
# each exact compiler error and the runtime failure.
takt_win_test(settings_logic_test ../tests/settings_logic_test.cpp)
set_tests_properties(settings_logic_test PROPERTIES TIMEOUT 15)

takt_win_test(pointer_input_test ../tests/pointer_input_test.cpp)

takt_win_test(settings_win_test tests/settings_win_test.cpp)
set_tests_properties(settings_win_test PROPERTIES TIMEOUT 15)

takt_win_test(leak_guard_test tests/leak_guard_test.cpp)
set_tests_properties(leak_guard_test PROPERTIES TIMEOUT 30)

foreach(part audio input overlay settings_ui engine)
    include(${CMAKE_CURRENT_LIST_DIR}/cmake/${part}.cmake OPTIONAL)
endforeach()
