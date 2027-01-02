# box_sizing: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(bs_core
    bs/score/calculation/score_calculator.cpp
    bs/construct/construction.cpp
    bs/solver.cpp
)
target_include_directories(bs_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(bs_core PUBLIC optimaru)
optimaru_catalog(bs_core bs)

add_executable(bs_demo main.cpp)
target_link_libraries(bs_demo PRIVATE bs_core)

add_executable(bs_test ${OPTIMARU_TESTS_DIR}/box_sizing/cpp/bs_test.cpp)
target_link_libraries(bs_test PRIVATE bs_core)

add_executable(bs_plugin_test ${OPTIMARU_TESTS_DIR}/box_sizing/cpp/bs_plugin_test.cpp)
target_link_libraries(bs_plugin_test PRIVATE bs_core)

add_test(NAME bs_test COMMAND bs_test)
add_test(NAME bs_plugin_test COMMAND bs_plugin_test)
