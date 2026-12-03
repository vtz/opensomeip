################################################################################
# Copyright (c) 2026 Vinicius Tadeu Zein
#
# SPDX-License-Identifier: Apache-2.0
################################################################################

add_executable(host_bench host_bench.cpp)
target_link_libraries(host_bench PRIVATE opensomeip)

if(WIN32)
    target_compile_definitions(host_bench PRIVATE NOMINMAX)
endif()

target_compile_definitions(host_bench PRIVATE "HOST_BENCH_BUILD_TYPE=\"$<UPPER_CASE:$<CONFIG>>\"")


# Pass git SHA at compile time
execute_process(
    COMMAND git rev-parse HEAD
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE _git_sha
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(_git_sha)
    target_compile_definitions(host_bench PRIVATE "HOST_BENCH_GIT_SHA=\"${_git_sha}\"")
endif()

# The report must not publish 0 when the estimator did not run. This file is
# included only when BUILD_BENCHMARKS is ON, so a missing estimate fails
# configuration of that optional target instead of baking in a placeholder.
find_package(Python3 COMPONENTS Interpreter QUIET)
set(_budget_script "${CMAKE_SOURCE_DIR}/scripts/static_memory_budget.py")
if(NOT Python3_FOUND OR NOT EXISTS "${_budget_script}")
    message(FATAL_ERROR
        "BUILD_BENCHMARKS requires Python3 and scripts/static_memory_budget.py")
endif()

execute_process(
    COMMAND ${Python3_EXECUTABLE} "${_budget_script}" --json
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE _budget_json
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
    RESULT_VARIABLE _budget_rc
)
if(NOT _budget_rc EQUAL 0)
    message(FATAL_ERROR
        "static_memory_budget.py failed (rc=${_budget_rc}); "
        "refusing to build host_bench without a footprint estimate")
endif()

string(JSON _footprint ERROR_VARIABLE _footprint_err GET "${_budget_json}" "total_bytes")
if(NOT _footprint_err STREQUAL "NOTFOUND" OR NOT _footprint MATCHES "^[0-9]+$")
    message(FATAL_ERROR
        "static_memory_budget.py JSON has no numeric total_bytes; "
        "refusing to build host_bench without a footprint estimate")
endif()
target_compile_definitions(host_bench PRIVATE "HOST_BENCH_STATIC_FOOTPRINT=${_footprint}")

# Ensure the output directory exists at build time
add_custom_command(TARGET host_bench POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/perf"
)
