# school_timetabling: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(st_core
    st/score/calculation/score_calculator.cpp
    st/solver.cpp
)
target_include_directories(st_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(st_core PUBLIC optimaru)

add_executable(st_demo main.cpp)
target_link_libraries(st_demo PRIVATE st_core)

add_executable(st_test ${OPTIMARU_TESTS_DIR}/school_timetabling/cpp/st_test.cpp)
target_link_libraries(st_test PRIVATE st_core)

# The canonical domain (st::canon), a library of its own beside the quickstart model.
add_library(st_canon
    st/score/calculation/canonical_score_calculator.cpp
    st/canonical_solver.cpp
)
target_include_directories(st_canon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(st_canon PUBLIC optimaru)
optimaru_catalog(st_canon st)

add_executable(st_canonical_test ${OPTIMARU_TESTS_DIR}/school_timetabling/cpp/st_canonical_test.cpp)
target_link_libraries(st_canonical_test PRIVATE st_canon)

# The constraint assembly of st/canonical_constraints.hpp against an independent count.
add_executable(st_canonical_plugin_test ${OPTIMARU_TESTS_DIR}/school_timetabling/cpp/st_canonical_plugin_test.cpp)
target_link_libraries(st_canonical_plugin_test PRIVATE st_canon)

# Solution quality against CP-SAT, run by school-timetabling-quickstart-compare
# (benchmarks/school-timetabling/cpsat), which also makes the instances.
add_executable(st_quality_bench ${OPTIMARU_BENCHMARKS_DIR}/school-timetabling/cpp/st_quality_bench.cpp)
target_link_libraries(st_quality_bench PRIVATE st_core)

add_test(NAME st_test COMMAND st_test)
add_test(NAME st_canonical_test COMMAND st_canonical_test)
add_test(NAME st_canonical_plugin_test COMMAND st_canonical_plugin_test)
