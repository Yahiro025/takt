# takt-settings on Windows (plan step 8): the same src/ui sources as the
# root CMakeLists.txt, except src/ui/systemctl.cpp -> ui/autostart_win.cpp.
add_executable(takt-settings WIN32
    ../src/ui/takt_settings_main.cpp
    ../src/ui/app.cpp
    ../src/ui/tabs.cpp
    ../src/ui/visualizer_tab.cpp
    ../src/ui/sound_controls.cpp
    ../src/ui/kbus_client.cpp
    ui/autostart_win.cpp
    ${TAKT_WIN_APP_RC}
)
target_include_directories(takt-settings PRIVATE ../src ../src/ui)
target_link_libraries(takt-settings PRIVATE PkgConfig::GTK4)
target_compile_options(takt-settings PRIVATE -Wall -Wextra)
# Dev/unpackaged-run fallback icon path, same as the root build.
target_compile_definitions(takt-settings PRIVATE
    TAKT_ICON_DEV_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../assets/icons/takt.svg")

# Test-only fake org.takt.Control1 service (smoke helper, no add_test).
add_executable(fake_takt_service ../tests/fake_takt_service.cpp)
target_link_libraries(fake_takt_service PRIVATE PkgConfig::GIO)
target_compile_options(fake_takt_service PRIVATE -Wall -Wextra)

add_executable(sound_controls_test
    ../tests/sound_controls_test.cpp
    ../src/ui/sound_controls.cpp
    ../src/ui/kbus_client.cpp)
target_include_directories(sound_controls_test PRIVATE ../src)
target_link_libraries(sound_controls_test PRIVATE PkgConfig::GTK4)
target_compile_options(sound_controls_test PRIVATE -Wall -Wextra -UNDEBUG)
add_test(NAME sound_controls_test COMMAND sound_controls_test)
set_tests_properties(sound_controls_test PROPERTIES TIMEOUT 15 SKIP_RETURN_CODE 77)
