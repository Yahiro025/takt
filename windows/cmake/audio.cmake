target_sources(takt_win_core PRIVATE audio_boundary.cpp)
target_link_libraries(takt_win_core PUBLIC ole32 avrt uuid)

takt_win_test(audio_boundary_win_test tests/audio_boundary_win_test.cpp)
