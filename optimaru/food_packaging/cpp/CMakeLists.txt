# food_packaging: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(fp_core
    fp/score/calculation/score_calculator.cpp
    fp/solver.cpp
    fp/model/demo_data.cpp
)
target_include_directories(fp_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fp_core PUBLIC optimaru)
optimaru_catalog(fp_core fp)

add_executable(fp_demo main.cpp)
target_link_libraries(fp_demo PRIVATE fp_core)

add_executable(fp_test ${OPTIMARU_TESTS_DIR}/food_packaging/cpp/fp_test.cpp)
target_link_libraries(fp_test PRIVATE fp_core)

add_executable(fp_plugin_test ${OPTIMARU_TESTS_DIR}/food_packaging/cpp/fp_plugin_test.cpp)
target_link_libraries(fp_plugin_test PRIVATE fp_core)

add_test(NAME fp_test COMMAND fp_test)
add_test(NAME fp_plugin_test COMMAND fp_plugin_test)
