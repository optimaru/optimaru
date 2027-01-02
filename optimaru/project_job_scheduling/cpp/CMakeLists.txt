# project_job_scheduling: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(pjs_core
    pjs/score/calculation/score_calculator.cpp
    pjs/solver.cpp
)
target_include_directories(pjs_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pjs_core PUBLIC optimaru)
optimaru_catalog(pjs_core pjs)

add_executable(pjs_demo main.cpp)
target_link_libraries(pjs_demo PRIVATE pjs_core)

add_executable(pjs_test ${OPTIMARU_TESTS_DIR}/project_job_scheduling/cpp/pjs_test.cpp)
target_link_libraries(pjs_test PRIVATE pjs_core)

add_executable(pjs_plugin_test ${OPTIMARU_TESTS_DIR}/project_job_scheduling/cpp/pjs_plugin_test.cpp)
target_link_libraries(pjs_plugin_test PRIVATE pjs_core)

add_test(NAME pjs_test COMMAND pjs_test)
add_test(NAME pjs_plugin_test COMMAND pjs_plugin_test)
