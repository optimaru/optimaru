# meeting_scheduling: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(ms_core
    ms/score/calculation/score_calculator.cpp
    ms/solver.cpp
)
target_include_directories(ms_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ms_core PUBLIC optimaru)
optimaru_catalog(ms_core ms)

add_executable(ms_demo main.cpp)
target_link_libraries(ms_demo PRIVATE ms_core)

add_executable(ms_test ${OPTIMARU_TESTS_DIR}/meeting_scheduling/cpp/ms_test.cpp)
target_link_libraries(ms_test PRIVATE ms_core)

# Benchmark on the instances of meeting-scheduling-dump-instances, with knob overrides.
add_executable(ms_quality_bench ${OPTIMARU_BENCHMARKS_DIR}/meeting-scheduling/cpp/ms_quality_bench.cpp)
target_link_libraries(ms_quality_bench PRIVATE ms_core)

add_executable(ms_plugin_test ${OPTIMARU_TESTS_DIR}/meeting_scheduling/cpp/ms_plugin_test.cpp)
target_link_libraries(ms_plugin_test PRIVATE ms_core)

add_test(NAME ms_test COMMAND ms_test)
add_test(NAME ms_plugin_test COMMAND ms_plugin_test)
