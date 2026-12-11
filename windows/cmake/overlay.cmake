target_sources(takt_win_core PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../visualizer_service.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../overlay_win.cpp"
)
target_link_libraries(takt_win_core PUBLIC PkgConfig::CAIRO user32 gdi32)
