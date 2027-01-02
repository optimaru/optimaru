# sports_league_scheduling: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(sls_core
    sls/score/calculation/score_calculator.cpp
    sls/solver.cpp
)
target_include_directories(sls_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sls_core PUBLIC optimaru)
optimaru_catalog(sls_core sls)

add_executable(sls_demo main.cpp)
target_link_libraries(sls_demo PRIVATE sls_core)

add_executable(sls_test ${OPTIMARU_TESTS_DIR}/sports_league_scheduling/cpp/sls_test.cpp)
target_link_libraries(sls_test PRIVATE sls_core)

add_executable(sls_plugin_test ${OPTIMARU_TESTS_DIR}/sports_league_scheduling/cpp/sls_plugin_test.cpp)
target_link_libraries(sls_plugin_test PRIVATE sls_core)

add_test(NAME sls_test COMMAND sls_test)
add_test(NAME sls_plugin_test COMMAND sls_plugin_test)
