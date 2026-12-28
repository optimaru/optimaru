# employee_scheduling: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(es_core
    es/score/calculation/score_calculator.cpp
    es/solver.cpp
)
target_include_directories(es_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(es_core PUBLIC optimaru)
target_compile_options(es_core PRIVATE -Wall -Wextra)

# Checks every default constraint alone and the default assembly against a full recompute, then
# solves a small roster.
add_executable(es_demo main.cpp)
target_link_libraries(es_demo PRIVATE es_core)
target_compile_options(es_demo PRIVATE -Wall -Wextra)

add_executable(es_plugin_test ${OPTIMARU_TESTS_DIR}/employee_scheduling/cpp/es_plugin_test.cpp)
target_link_libraries(es_plugin_test PRIVATE es_core)
target_compile_options(es_plugin_test PRIVATE -Wall -Wextra)

add_test(NAME es_demo COMMAND es_demo 5 4 1)
add_test(NAME es_plugin_test COMMAND es_plugin_test)
