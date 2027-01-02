
add_library(vrp_core
    vrp/model/haversine.cpp
    vrp/score/calculation/score_calculator.cpp
    vrp/solver.cpp
    vrp/model/demo_data.cpp
    vrp/move/custom/visit_insertion.cpp
    vrp/move/custom/group_moves.cpp
)
target_include_directories(vrp_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(vrp_core PUBLIC optimaru)
optimaru_catalog(vrp_core vrp)

add_executable(vrp_demo main.cpp)
target_link_libraries(vrp_demo PRIVATE vrp_core)

add_executable(vrp_test ${OPTIMARU_TESTS_DIR}/vehicle_routing/cpp/vrp_test.cpp)
target_link_libraries(vrp_test PRIVATE vrp_core)

add_executable(vrp_plugin_test ${OPTIMARU_TESTS_DIR}/vehicle_routing/cpp/vrp_plugin_test.cpp)
target_link_libraries(vrp_plugin_test PRIVATE vrp_core)

add_executable(vrp_group_moves_test ${OPTIMARU_TESTS_DIR}/vehicle_routing/cpp/vrp_group_moves_test.cpp)
target_link_libraries(vrp_group_moves_test PRIVATE vrp_core)

add_test(NAME vrp_test COMMAND vrp_test)
add_test(NAME vrp_plugin_test COMMAND vrp_plugin_test)
add_test(NAME vrp_group_moves_test COMMAND vrp_group_moves_test)
