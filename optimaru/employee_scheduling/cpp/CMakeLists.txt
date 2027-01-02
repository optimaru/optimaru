# employee_scheduling: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(es_core
    es/construct/construction.cpp
    es/score/calculation/score_calculator.cpp
    es/solver.cpp
)
target_include_directories(es_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(es_core PUBLIC optimaru)
optimaru_catalog(es_core es)

add_executable(es_demo main.cpp)
target_link_libraries(es_demo PRIVATE es_core)

add_executable(es_plugin_test ${OPTIMARU_TESTS_DIR}/employee_scheduling/cpp/es_plugin_test.cpp)
target_link_libraries(es_plugin_test PRIVATE es_core)

add_test(NAME es_plugin_test COMMAND es_plugin_test)
