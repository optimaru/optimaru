# task_assigning: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(ta_core
    ta/score/calculation/score_calculator.cpp
    ta/solver.cpp
)
target_include_directories(ta_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ta_core PUBLIC optimaru)
optimaru_catalog(ta_core ta)

add_executable(ta_demo main.cpp)
target_link_libraries(ta_demo PRIVATE ta_core)

add_executable(ta_test ${OPTIMARU_TESTS_DIR}/task_assigning/cpp/ta_test.cpp)
target_link_libraries(ta_test PRIVATE ta_core)

add_executable(ta_plugin_test ${OPTIMARU_TESTS_DIR}/task_assigning/cpp/ta_plugin_test.cpp)
target_link_libraries(ta_plugin_test PRIVATE ta_core)

add_test(NAME ta_test COMMAND ta_test)
add_test(NAME ta_plugin_test COMMAND ta_plugin_test)
