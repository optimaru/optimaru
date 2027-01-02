# semiconductor_scheduling: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(fab_core
    fab/model/decoder.cpp
    fab/score/calculation/score_calculator.cpp
    fab/score/calculation/evaluator.cpp
    fab/solver.cpp
)
target_include_directories(fab_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fab_core PUBLIC optimaru)
optimaru_catalog(fab_core fab)

add_executable(fab_demo main.cpp)
target_link_libraries(fab_demo PRIVATE fab_core)

add_executable(fab_test ${OPTIMARU_TESTS_DIR}/semiconductor_scheduling/cpp/fab_test.cpp)
target_link_libraries(fab_test PRIVATE fab_core)

add_executable(fab_plugin_test ${OPTIMARU_TESTS_DIR}/semiconductor_scheduling/cpp/fab_plugin_test.cpp)
target_link_libraries(fab_plugin_test PRIVATE fab_core)

add_test(NAME fab_test COMMAND fab_test)
add_test(NAME fab_plugin_test COMMAND fab_plugin_test)
