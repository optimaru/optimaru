# maintenance_scheduling: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(mnt_core
    mnt/score/calculation/score_calculator.cpp
    mnt/solver.cpp
    mnt/model/demo_data.cpp
)
target_include_directories(mnt_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mnt_core PUBLIC optimaru)
optimaru_catalog(mnt_core mnt)

add_executable(mnt_demo main.cpp)
target_link_libraries(mnt_demo PRIVATE mnt_core)

add_executable(mnt_test ${OPTIMARU_TESTS_DIR}/maintenance_scheduling/cpp/mnt_test.cpp)
target_link_libraries(mnt_test PRIVATE mnt_core)

add_executable(mnt_plugin_test ${OPTIMARU_TESTS_DIR}/maintenance_scheduling/cpp/mnt_plugin_test.cpp)
target_link_libraries(mnt_plugin_test PRIVATE mnt_core)

add_test(NAME mnt_test COMMAND mnt_test)
add_test(NAME mnt_plugin_test COMMAND mnt_plugin_test)
