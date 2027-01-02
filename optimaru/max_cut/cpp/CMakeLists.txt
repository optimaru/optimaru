# max_cut: the C++ core, its demo and its tests. Added by the root CMakeLists.txt.

add_library(mc_core
    mc/score/calculation/score_calculator.cpp
    mc/solver.cpp
)
target_include_directories(mc_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mc_core PUBLIC optimaru)
optimaru_catalog(mc_core mc)

add_executable(mc_demo main.cpp)
target_link_libraries(mc_demo PRIVATE mc_core)

# Per-constraint hand checks, the start partition, the default assembly ==
# full recompute on random moves, ScoreChecks::Full, exact-size, pinning,
# zero-budget and brute-force solves.
add_executable(mc_test ${OPTIMARU_TESTS_DIR}/max_cut/cpp/mc_test.cpp)
target_link_libraries(mc_test PRIVATE mc_core)

# The constraint components (mc/constraints.hpp): the score decomposed into
# one component per constraint on the engine's DecomposedObjective,
# checked bit-for-bit against the full recompute.
add_executable(mc_plugin_test ${OPTIMARU_TESTS_DIR}/max_cut/cpp/mc_plugin_test.cpp)
target_link_libraries(mc_plugin_test PRIVATE mc_core)

add_test(NAME mc_test COMMAND mc_test)
add_test(NAME mc_plugin_test COMMAND mc_plugin_test)
