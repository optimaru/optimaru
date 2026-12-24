cmake_minimum_required(VERSION 3.16)
project(optimaru CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# The engine: header-only, in core/optimaru/ (#include "optimaru/...").
# Multi-start solves run on std::thread, so consumers link the platform's
# thread library through the target.
find_package(Threads REQUIRED)
add_library(optimaru INTERFACE)
add_library(optimaru::optimaru ALIAS optimaru)
target_include_directories(optimaru INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_compile_features(optimaru INTERFACE cxx_std_17)
target_link_libraries(optimaru INTERFACE Threads::Threads)

# Tests, demos and benches only when built standalone, not when pulled in via
# add_subdirectory.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    enable_testing()

    # Sanitizers for everything built below (tests, demos, benches), e.g.
    # -DOPTIMARU_SANITIZE=address,undefined or -DOPTIMARU_SANITIZE=thread
    # (CONTRIBUTING.md, "Sanitizers"). A finding fails the test that hit it.
    set(OPTIMARU_SANITIZE "" CACHE STRING
        "Sanitizers to build the tests with: address,undefined or thread (empty: none)")
    set_property(CACHE OPTIMARU_SANITIZE PROPERTY STRINGS "" "address,undefined" "thread")
    if(OPTIMARU_SANITIZE)
        add_compile_options(-fsanitize=${OPTIMARU_SANITIZE} -fno-sanitize-recover=all
                            -fno-omit-frame-pointer -g)
        add_link_options(-fsanitize=${OPTIMARU_SANITIZE})
    endif()
    set(OPTIMARU_TESTS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    set(OPTIMARU_BENCHMARKS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/benchmarks)

    # Engine tests.
    option(OPTIMARU_ENGINE_TESTS "Build the engine tests in tests/engine" ON)
    if(OPTIMARU_ENGINE_TESTS)
        add_executable(engine_test tests/engine/engine_test.cpp)
        target_link_libraries(engine_test PRIVATE optimaru Threads::Threads)
        target_compile_options(engine_test PRIVATE -Wall -Wextra)

        # Levels, the medium fold and the knob guards.
        add_executable(constraint_level_test tests/engine/constraint_level_test.cpp)
        target_link_libraries(constraint_level_test PRIVATE optimaru)
        target_compile_options(constraint_level_test PRIVATE -Wall -Wextra)

        # The bookkeeping behind the routing use cases' group constraints.
        add_executable(group_placement_test tests/engine/group_placement_test.cpp)
        target_link_libraries(group_placement_test PRIVATE optimaru)
        target_compile_options(group_placement_test PRIVATE -Wall -Wextra)

        # The distance from a reference plan (minimal-disruption replanning).
        add_executable(disruption_test tests/engine/disruption_test.cpp)
        target_link_libraries(disruption_test PRIVATE optimaru Threads::Threads)
        target_compile_options(disruption_test PRIVATE -Wall -Wextra)
        # Recommend and explain placements, against brute force.
        add_executable(placement_analysis_test tests/engine/placement_analysis_test.cpp)
        target_link_libraries(placement_analysis_test PRIVATE optimaru)
        target_compile_options(placement_analysis_test PRIVATE -Wall -Wextra)
        # The generic Kempe chain move of the assignment shape.
        add_executable(kempe_chain_test tests/engine/kempe_chain_test.cpp)
        target_link_libraries(kempe_chain_test PRIVATE optimaru Threads::Threads)
        target_compile_options(kempe_chain_test PRIVATE -Wall -Wextra)
        # A build's own run settings, with a pretend build's header on the include path.
        add_executable(run_extension_test tests/engine/run_extension_test.cpp)
        target_include_directories(run_extension_test PRIVATE tests/engine/run_extension
                                   optimaru/food_packaging/cpp)
        target_link_libraries(run_extension_test PRIVATE optimaru)
        target_compile_options(run_extension_test PRIVATE -Wall -Wextra)

        # Moves loaded into a running program: the test loads what these build. The third is the
        # first with the id of other headers. Their writes are checked, as optimaru.moves builds a
        # library, and so are the test's own moves.
        add_library(move_library_levels MODULE tests/engine/move_library/levels_library.cpp)
        add_library(move_library_lines MODULE tests/engine/move_library/lines_library.cpp)
        add_library(move_library_other_headers MODULE
            tests/engine/move_library/levels_library.cpp)
        target_compile_definitions(move_library_other_headers PRIVATE
            OPTIMARU_HEADERS_ID=another_version)
        set(move_libraries move_library_levels move_library_lines move_library_other_headers)
        foreach(library IN LISTS move_libraries)
            target_link_libraries(${library} PRIVATE optimaru)
            target_compile_options(${library} PRIVATE -Wall -Wextra)
            target_compile_definitions(${library} PRIVATE OPTIMARU_CHECK_WRITES)
            set_target_properties(${library} PROPERTIES
                CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
        endforeach()
        add_executable(move_library_test tests/engine/move_library_test.cpp)
        target_link_libraries(move_library_test PRIVATE
            optimaru Threads::Threads ${CMAKE_DL_LIBS})
        target_compile_options(move_library_test PRIVATE -Wall -Wextra)
        target_compile_definitions(move_library_test PRIVATE OPTIMARU_CHECK_WRITES)
        add_dependencies(move_library_test ${move_libraries})

        # The step-by-step example of docs/extending-step-by-step.md: built and
        # checked with the engine tests so that its code keeps compiling.
        add_executable(extending_tutorial examples/extending/tutorial.cpp)
        target_link_libraries(extending_tutorial PRIVATE optimaru)
        target_compile_options(extending_tutorial PRIVATE -Wall -Wextra)

        add_test(NAME engine_test COMMAND engine_test)
        add_test(NAME constraint_level_test COMMAND constraint_level_test)
        add_test(NAME group_placement_test COMMAND group_placement_test)
        add_test(NAME disruption_test COMMAND disruption_test)
        add_test(NAME placement_analysis_test COMMAND placement_analysis_test)
        add_test(NAME kempe_chain_test COMMAND kempe_chain_test)
        add_test(NAME run_extension_test COMMAND run_extension_test)
        add_test(NAME move_library_test COMMAND move_library_test
            $<TARGET_FILE:move_library_levels> $<TARGET_FILE:move_library_lines>
            $<TARGET_FILE:move_library_other_headers>)
        add_test(NAME extending_tutorial COMMAND extending_tutorial)
    endif()

    # Use cases: each optimaru/<use case>/cpp/ builds its core library, its demo,
    # the C++ tests in tests/<use case>/cpp/ and, where there is one, the quality
    # bench in benchmarks/<slug>/cpp/.
    set(OPTIMARU_ALL_USE_CASES
        assembly_line_balancing bed_allocation bin_packing box_sizing conference_scheduling
        container_loading employee_scheduling facility_location flight_crew_scheduling
        food_packaging
        knapsack maintenance_scheduling max_cut meeting_scheduling order_picking
        pickup_delivery project_job_scheduling quadratic_assignment school_timetabling
        semiconductor_scheduling sports_league_scheduling task_assigning
        tournament_scheduling vehicle_routing)
    set(OPTIMARU_USE_CASES "all" CACHE STRING
        "Use cases to build: \"all\", \"none\" or a list such as knapsack,vehicle_routing")
    if(OPTIMARU_USE_CASES STREQUAL "all")
        set(selected ${OPTIMARU_ALL_USE_CASES})
    elseif(OPTIMARU_USE_CASES STREQUAL "none")
        set(selected "")
    else()
        # The same spelling setup.py takes: commas, spaces (or CMake's ;) between names.
        string(REGEX REPLACE "[ ,;]+" ";" selected "${OPTIMARU_USE_CASES}")
        string(REGEX REPLACE "^;|;$" "" selected "${selected}")
    endif()
    foreach(use_case IN LISTS selected)
        if(NOT use_case IN_LIST OPTIMARU_ALL_USE_CASES)
            message(FATAL_ERROR "OPTIMARU_USE_CASES: unknown use case '${use_case}'")
        endif()
        add_subdirectory(optimaru/${use_case}/cpp ${use_case})
    endforeach()
endif()
