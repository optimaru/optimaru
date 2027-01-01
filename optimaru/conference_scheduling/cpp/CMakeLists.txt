# conference_scheduling: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(cs_core
    cs/score/calculation/score_calculator.cpp
    cs/score/calculation/tallies.cpp
    cs/solver.cpp
)
target_include_directories(cs_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cs_core PUBLIC optimaru)
target_compile_options(cs_core PRIVATE -Wall -Wextra)

add_executable(cs_demo main.cpp)
target_link_libraries(cs_demo PRIVATE cs_core)
target_compile_options(cs_demo PRIVATE -Wall -Wextra)

add_executable(cs_test ${OPTIMARU_TESTS_DIR}/conference_scheduling/cpp/cs_test.cpp)
target_link_libraries(cs_test PRIVATE cs_core)
target_compile_options(cs_test PRIVATE -Wall -Wextra)

# Best score over time, cost per constraint and moves/s on the instances of
# conference-scheduling-dump-instances.
add_executable(cs_quality_bench ${OPTIMARU_BENCHMARKS_DIR}/conference-scheduling/cpp/cs_quality_bench.cpp)
target_link_libraries(cs_quality_bench PRIVATE cs_core)
target_compile_options(cs_quality_bench PRIVATE -Wall -Wextra)

# The constraint assembly against the full recompute.
add_executable(cs_plugin_test ${OPTIMARU_TESTS_DIR}/conference_scheduling/cpp/cs_plugin_test.cpp)
target_link_libraries(cs_plugin_test PRIVATE cs_core)
target_compile_options(cs_plugin_test PRIVATE -Wall -Wextra)

add_test(NAME cs_test COMMAND cs_test)
add_test(NAME cs_plugin_test COMMAND cs_plugin_test)
