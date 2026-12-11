# Raw Input capture (plan step 6).
target_sources(takt_win_core PRIVATE input_capture.cpp)
target_link_libraries(takt_win_core PUBLIC user32 wtsapi32)

takt_win_test(scancode_map_test tests/scancode_map_test.cpp)
