# semiconductor_scheduling: the C++ core, its demo and its tests. Added by the root CMakeLists.txt,
# which defines the header-only engine target `optimaru`.

find_package(Threads REQUIRED)

add_library(fab_core
    fab/model/decoder.cpp
    fab/score/calculation/score_calculator.cpp
    fab/score/calculation/evaluator.cpp
    fab/solver.cpp
)
target_include_directories(fab_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fab_core PUBLIC optimaru Threads::Threads)
target_compile_options(fab_core PRIVATE -Wall -Wextra)

add_executable(fab_demo main.cpp)
target_link_libraries(fab_demo PRIVATE fab_core)
target_compile_options(fab_demo PRIVATE -Wall -Wextra)

# Decoder fixtures, hand-calculated positive and zero cases per constraint,
# the default assembly == full recompute on random move sequences, solver contracts.
add_executable(fab_test ${OPTIMARU_TESTS_DIR}/semiconductor_scheduling/cpp/fab_test.cpp)
target_link_libraries(fab_test PRIVATE fab_core)
target_compile_options(fab_test PRIVATE -Wall -Wextra)

# The constraint assembly (fab/constraints.hpp): the same terms as one
# component each on the engine's DecomposedObjective, checked bit-for-bit
# against the full recompute.
add_executable(fab_plugin_test ${OPTIMARU_TESTS_DIR}/semiconductor_scheduling/cpp/fab_plugin_test.cpp)
target_link_libraries(fab_plugin_test PRIVATE fab_core)
target_compile_options(fab_plugin_test PRIVATE -Wall -Wextra)

add_test(NAME fab_test COMMAND fab_test)
add_test(NAME fab_plugin_test COMMAND fab_plugin_test)
