target_sources(takt_win_core PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../engine_controller.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../control_service.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../tray_win.cpp"
)
target_link_libraries(takt_win_core PUBLIC PkgConfig::GIO PkgConfig::GLIB shell32 user32)
target_compile_definitions(takt_win_core PUBLIC
    TAKT_ASSET_DIR_DEFAULT="${CMAKE_CURRENT_LIST_DIR}/../../assets"
)

add_executable(takt WIN32 "${CMAKE_CURRENT_LIST_DIR}/../main_engine.cpp" ${TAKT_WIN_ENGINE_RC})
target_link_libraries(takt PRIVATE takt_win_core PkgConfig::GIO PkgConfig::GLIB shell32 user32)
target_compile_options(takt PRIVATE -Wall -Wextra)

add_executable(takt_cli "${CMAKE_CURRENT_LIST_DIR}/../main_cli.cpp" ${TAKT_WIN_APP_RC})
set_target_properties(takt_cli PROPERTIES OUTPUT_NAME takt SUFFIX ".com")
target_link_libraries(takt_cli PRIVATE takt_win_core PkgConfig::GIO PkgConfig::GLIB shell32 user32)
target_compile_options(takt_cli PRIVATE -Wall -Wextra)
