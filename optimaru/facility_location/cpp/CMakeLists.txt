# facility_location: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(fl_core
    fl/score/calculation/score_calculator.cpp
    fl/solver.cpp
)
target_include_directories(fl_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fl_core PUBLIC optimaru)
optimaru_catalog(fl_core fl)

add_executable(fl_demo main.cpp)
target_link_libraries(fl_demo PRIVATE fl_core)

add_executable(fl_test ${OPTIMARU_TESTS_DIR}/facility_location/cpp/fl_test.cpp)
target_link_libraries(fl_test PRIVATE fl_core)

add_executable(fl_plugin_test ${OPTIMARU_TESTS_DIR}/facility_location/cpp/fl_plugin_test.cpp)
target_link_libraries(fl_plugin_test PRIVATE fl_core)

add_test(NAME fl_test COMMAND fl_test)
add_test(NAME fl_plugin_test COMMAND fl_plugin_test)
