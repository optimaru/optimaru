cmake_minimum_required(VERSION 3.16)
project(optimaru CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# The engine: header-only, in core/optimaru/. Multi-start solves need threads.
find_package(Threads REQUIRED)
add_library(optimaru INTERFACE)
add_library(optimaru::optimaru ALIAS optimaru)
target_include_directories(optimaru INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_compile_features(optimaru INTERFACE cxx_std_17)
target_link_libraries(optimaru INTERFACE Threads::Threads)

# Writes the lists of constraints and moves of a use case (scripts/catalog.py) and puts them on
# the include path of `target`. A third argument names the use case's cpp/ folder when it is not
# the current one. Adding or removing a file configures again.
function(optimaru_catalog target namespace)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    set(cpp ${CMAKE_CURRENT_SOURCE_DIR}/${ARGN})
    file(GLOB_RECURSE files CONFIGURE_DEPENDS
        ${cpp}/${namespace}/score/constraint/*.hpp ${cpp}/${namespace}/move/custom/*.hpp)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${optimaru_SOURCE_DIR}/scripts/catalog.py)
    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${optimaru_SOURCE_DIR}/scripts/catalog.py
            --headers ${cpp} ${CMAKE_CURRENT_BINARY_DIR}/catalog
        RESULT_VARIABLE failed)
    if(failed)
        message(FATAL_ERROR "scripts/catalog.py failed for ${cpp}")
    endif()
    target_include_directories(${target} PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/catalog)
endfunction()

# Tests, demos and benches only when built standalone.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    enable_testing()
    add_compile_options(-Wall -Wextra)

    # Sanitizers for the tests, demos and benches, e.g. address,undefined or thread
    # (docs/testing.md, "Sanitizers").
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
        file(GLOB tests CONFIGURE_DEPENDS ${OPTIMARU_TESTS_DIR}/engine/*_test.cpp)
        foreach(source IN LISTS tests)
            get_filename_component(test ${source} NAME_WE)
            add_executable(${test} ${source})
            target_link_libraries(${test} PRIVATE optimaru)
            if(NOT test STREQUAL move_library_test)  # started with its libraries, below
                add_test(NAME ${test} COMMAND ${test})
            endif()
        endforeach()

        # A build's own run settings, with a pretend build's header on the include path.
        target_include_directories(run_extension_test PRIVATE tests/engine/run_extension
                                   optimaru/food_packaging/cpp)
        optimaru_catalog(run_extension_test fp optimaru/food_packaging/cpp)

        # Libraries that move_library_test loads. The third is the first with the id of other
        # headers. OPTIMARU_CHECK_WRITES checks their writes, as in a build by optimaru.moves, and
        # those of the test's own moves.
        add_library(move_library_levels MODULE tests/engine/move_library/levels_library.cpp)
        add_library(move_library_lines MODULE tests/engine/move_library/lines_library.cpp)
        add_library(move_library_other_headers MODULE
            tests/engine/move_library/levels_library.cpp)
        target_compile_definitions(move_library_other_headers PRIVATE
            OPTIMARU_HEADERS_ID=another_version)
        set(move_libraries move_library_levels move_library_lines move_library_other_headers)
        foreach(library IN LISTS move_libraries)
            target_link_libraries(${library} PRIVATE optimaru)
            target_compile_definitions(${library} PRIVATE OPTIMARU_CHECK_WRITES)
            set_target_properties(${library} PROPERTIES
                CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
        endforeach()
        target_link_libraries(move_library_test PRIVATE ${CMAKE_DL_LIBS})
        target_compile_definitions(move_library_test PRIVATE OPTIMARU_CHECK_WRITES)
        add_dependencies(move_library_test ${move_libraries})
        add_test(NAME move_library_test COMMAND move_library_test
            $<TARGET_FILE:move_library_levels> $<TARGET_FILE:move_library_lines>
            $<TARGET_FILE:move_library_other_headers>)

        # The example of docs/extending-step-by-step.md, built with the engine tests so that it
        # keeps compiling.
        add_executable(extending_tutorial examples/extending/tutorial.cpp)
        target_link_libraries(extending_tutorial PRIVATE optimaru)
        add_test(NAME extending_tutorial COMMAND extending_tutorial)
    endif()

    # Each optimaru/<use case>/cpp/ builds its core library, its demo, the C++ tests in tests/<use
    # case>/cpp/ and, where there is one, the quality bench in benchmarks/<slug>/cpp/.
    file(GLOB use_cases RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/optimaru CONFIGURE_DEPENDS
         optimaru/*/_core.pyi)
    list(TRANSFORM use_cases REPLACE "/_core.pyi" "")
    set(OPTIMARU_USE_CASES "all" CACHE STRING
        "Use cases to build: \"all\", \"none\" or a list such as knapsack,vehicle_routing")
    if(OPTIMARU_USE_CASES STREQUAL "all")
        set(selected ${use_cases})
    elseif(OPTIMARU_USE_CASES STREQUAL "none")
        set(selected "")
    else()
        # The same spelling setup.py takes: commas, spaces (or CMake's ;) between names.
        string(REGEX REPLACE "[ ,;]+" ";" selected "${OPTIMARU_USE_CASES}")
        string(REGEX REPLACE "^;|;$" "" selected "${selected}")
    endif()
    foreach(use_case IN LISTS selected)
        if(NOT use_case IN_LIST use_cases)
            message(FATAL_ERROR "OPTIMARU_USE_CASES: unknown use case '${use_case}'")
        endif()
        add_subdirectory(optimaru/${use_case}/cpp ${use_case})
    endforeach()
endif()
