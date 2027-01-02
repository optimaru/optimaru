# bed_allocation: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(ba_core
    ba/score/calculation/score_calculator.cpp
    ba/solver.cpp
)
target_include_directories(ba_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ba_core PUBLIC optimaru)
optimaru_catalog(ba_core ba)

add_executable(ba_demo main.cpp)
target_link_libraries(ba_demo PRIVATE ba_core)

add_executable(ba_test ${OPTIMARU_TESTS_DIR}/bed_allocation/cpp/ba_test.cpp)
target_link_libraries(ba_test PRIVATE ba_core)

add_executable(ba_plugin_test ${OPTIMARU_TESTS_DIR}/bed_allocation/cpp/ba_plugin_test.cpp)
target_link_libraries(ba_plugin_test PRIVATE ba_core)

# Runs the dumped comparison instances (bed-allocation-dump-instances) on the engine alone.
add_executable(ba_quality_bench ${OPTIMARU_BENCHMARKS_DIR}/bed-allocation/cpp/ba_quality_bench.cpp)
target_link_libraries(ba_quality_bench PRIVATE ba_core)

add_test(NAME ba_test COMMAND ba_test)
add_test(NAME ba_plugin_test COMMAND ba_plugin_test)
