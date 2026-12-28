# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20)
project(decimal128_c_libbid C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# libbid's own makefile option names and defaults.
set(LIBBID_CALL_BY_REF 0 CACHE STRING "Pass operands and results by reference (0/1)")
set(LIBBID_GLOBAL_RND 0 CACHE STRING "Rounding mode is a global variable (0/1)")
set(LIBBID_GLOBAL_FLAGS 0 CACHE STRING "Status flags are a global variable (0/1)")
set(CONFIG "${LIBBID_CALL_BY_REF}${LIBBID_GLOBAL_RND}${LIBBID_GLOBAL_FLAGS}")
if(NOT CONFIG MATCHES "^[01][01][01]$")
    message(FATAL_ERROR "The three LIBBID options must each be 0 or 1")
endif()
# libbid's BID_BIG_ENDIAN: 1 puts the high 64 bits of a BID_UINT128 in w[0]. It sets
# only the order of the two words; each word is stored in the machine's own byte order.
set(LIBBID_BIG_ENDIAN 0 CACHE STRING "High word of BID_UINT128 in w[0] (0/1)")
if(NOT LIBBID_BIG_ENDIAN MATCHES "^[01]$")
    message(FATAL_ERROR "LIBBID_BIG_ENDIAN must be 0 or 1")
endif()
# The installed bid_conf.h is fixed to this configuration.
set(INCLUDE ${CMAKE_CURRENT_BINARY_DIR}/include)
configure_file(include/bid_conf.h.in ${INCLUDE}/bid_conf.h @ONLY)
configure_file(include/bid_functions.h ${INCLUDE}/bid_functions.h COPYONLY)

# The engine is compiled directly into libbid.a, so the library is one
# self-contained archive.
set(ENGINE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS ${ENGINE}/primitive/src/*.c ${ENGINE}/core/src/*.c)
add_library(engine OBJECT ${ENGINE_SOURCES})
add_library(bid STATIC src/bid_arith.c src/bid128_addsub.c src/bid128_binary.c src/bid128_div.c src/bid128_fma.c src/bid128_hypot.c src/bid128_log.c src/bid128_mul.c src/bid128_special.c src/bid128_sqrt.c src/bid128_cbrt.c src/bid128_compare.c src/bid128_composite.c src/bid128_exp.c src/bid128_exponent.c src/bid128_formats.c src/bid128_noncomp.c src/bid128_round_integral.c src/bid128_to_int.c src/bid128_from_string.c src/bid128_strtod.c src/bid128_to_string.c src/bid128_transcendental.c src/bid128_trig.c src/bid_fixed.c src/bid_fixed_hyperbolic.c src/bid_fixed_trig.c src/bid_base2_float_kernel.c
    src/entry.c $<TARGET_OBJECTS:engine>)
target_compile_options(bid PRIVATE -Wall -Wextra)
target_include_directories(bid PUBLIC $<BUILD_INTERFACE:${INCLUDE}>)
foreach(t engine bid)
    set_target_properties(${t} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(${t} PRIVATE ${ENGINE}/core/include ${ENGINE}/primitive/include)
    target_compile_options(${t} PRIVATE -fwrapv) # the engine relies on wrapping arithmetic
    target_compile_options(${t} PRIVATE -include ${CMAKE_CURRENT_SOURCE_DIR}/src/engine_names.h)
    target_compile_definitions(${t} PRIVATE VERIFY_ENABLED=$<CONFIG:Debug>)
    target_compile_definitions(${t} PRIVATE BID_BIG_ENDIAN=${LIBBID_BIG_ENDIAN})
endforeach()
# In configuration 000 the library's functions have libbid's signatures, so they take
# libbid's names (direct_names.h, made from entry.c's table) and entry.c adds no wrappers.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
if(CONFIG STREQUAL "000")
    set(DIRECT_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/src/make_direct_names.py)
    set(DIRECT_INPUTS ${CMAKE_CURRENT_SOURCE_DIR}/src/entry.c ${CMAKE_CURRENT_SOURCE_DIR}/include/bid_conf.h.in)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${DIRECT_SCRIPT} ${DIRECT_INPUTS})
    execute_process(COMMAND ${Python3_EXECUTABLE} ${DIRECT_SCRIPT} ${DIRECT_INPUTS} ${CMAKE_CURRENT_BINARY_DIR}/direct_names.h
        COMMAND_ERROR_IS_FATAL ANY)
    target_compile_options(bid PRIVATE "SHELL:-include ${CMAKE_CURRENT_BINARY_DIR}/direct_names.h")
endif()
target_link_libraries(bid PUBLIC m)

install(TARGETS bid ARCHIVE DESTINATION lib)
install(FILES ${INCLUDE}/bid_conf.h ${INCLUDE}/bid_functions.h DESTINATION include)

enable_testing()
set(SYMBOL_PREFIX "")
if(APPLE)
    set(SYMBOL_PREFIX "_")
endif()
add_test(NAME symbols COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_symbols.py
    ${CMAKE_NM} "${SYMBOL_PREFIX}" $<TARGET_FILE:bid>)

# The headers, as C and as C++.
configure_file(tests/test_headers.c ${CMAKE_CURRENT_BINARY_DIR}/test_headers_cxx.cpp COPYONLY)
add_executable(test_headers tests/test_headers.c)
add_executable(test_headers_cxx ${CMAKE_CURRENT_BINARY_DIR}/test_headers_cxx.cpp)
foreach(t test_headers test_headers_cxx)
    target_compile_options(${t} PRIVATE -Wall -Wextra -Wno-unused-variable)
    target_link_libraries(${t} PRIVATE bid)
    add_test(NAME ${t} COMMAND ${t})
endforeach()
find_package(Threads REQUIRED)
add_executable(test_threads tests/test_threads.c)
target_compile_options(test_threads PRIVATE -Wall -Wextra)
target_link_libraries(test_threads PRIVATE bid Threads::Threads)
add_test(NAME test_threads COMMAND test_threads)
# Asking the headers for another configuration must not compile.
math(EXPR OTHER "1 - ${LIBBID_GLOBAL_RND}")
add_test(NAME header_guard COMMAND ${CMAKE_C_COMPILER} -fsyntax-only -I${INCLUDE}
    -DDECIMAL_GLOBAL_ROUNDING=${OTHER} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_headers.c)
set_tests_properties(header_guard PROPERTIES WILL_FAIL TRUE)
set(TESTS_000 "")
if(CONFIG STREQUAL "000")
    set(TESTS_000 test_add test_binary test_cbrt test_exp_log test_misc test_pow test_special test_strings test_strtod test_trig test_inverse_trig test_hyperbolic) # they declare the functions themselves
endif()
foreach(t ${TESTS_000})
    add_executable(${t} tests/${t}.c)
    target_compile_options(${t} PRIVATE -Wall -Wextra)
    target_compile_definitions(${t} PRIVATE BID_BIG_ENDIAN=${LIBBID_BIG_ENDIAN})
    target_link_libraries(${t} PRIVATE bid)
    add_test(NAME ${t} COMMAND ${t})
endforeach()

# decTest, IBM's fptest and Cairo University's vectors, from the resources submodule.
if(CONFIG STREQUAL "000")
    set(ROSETTA_DATA ${CMAKE_CURRENT_SOURCE_DIR}/resources/rosetta)
    if(NOT EXISTS ${ROSETTA_DATA}/files.index)
        message(WARNING "The rosetta tests will fail without their data: git submodule update --init resources")
    endif()
    file(GLOB ROSETTA_SOURCES CONFIGURE_DEPENDS tests/rosetta/*.c)
    add_executable(rosetta ${ROSETTA_SOURCES})
    target_compile_options(rosetta PRIVATE -Wall -Wextra)
    target_compile_definitions(rosetta PRIVATE ROSETTA_DATA_DIR="${ROSETTA_DATA}")
    target_link_libraries(rosetta PRIVATE bid)
    foreach(source dectest fptest cairo)
        add_test(NAME rosetta_${source} COMMAND rosetta ${source})
    endforeach()
endif()

add_test(NAME coverage COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/coverage.py
    ${CMAKE_NM} "${SYMBOL_PREFIX}" $<TARGET_FILE:bid> ${CMAKE_CURRENT_SOURCE_DIR}/include/bid_functions.h
    ${CMAKE_CURRENT_SOURCE_DIR}/COVERAGE.md)
add_test(NAME install COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/install_check.py
    ${CMAKE_COMMAND} ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_C_COMPILER}
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_headers.c ${CMAKE_CURRENT_BINARY_DIR}/installed)

# Intel's example program for this configuration, unchanged.
set(EXAMPLE ${CMAKE_CURRENT_BINARY_DIR}/example)
configure_file(tests/intel/examples/main.c_${CONFIG} ${EXAMPLE}/main.c COPYONLY)
configure_file(tests/intel/examples/decimal.h_${CONFIG} ${EXAMPLE}/decimal.h COPYONLY)
add_executable(intel_example ${EXAMPLE}/main.c)
target_compile_options(intel_example PRIVATE -w)
target_compile_definitions(intel_example PRIVATE BID_BIG_ENDIAN=${LIBBID_BIG_ENDIAN})
target_link_libraries(intel_example PRIVATE bid)
add_test(NAME intel_example COMMAND intel_example)

# Intel's readtest, unchanged (tests/intel). Functions the library lacks are dummies.
set(INTEL ${CMAKE_CURRENT_SOURCE_DIR}/tests/intel)
add_library(readtest_obj OBJECT tests/intel/readtest.c)
target_compile_definitions(readtest_obj PRIVATE LINUX __intptr_t_defined
    DECIMAL_CALL_BY_REFERENCE=${LIBBID_CALL_BY_REF}
    DECIMAL_GLOBAL_ROUNDING=${LIBBID_GLOBAL_RND}
    DECIMAL_GLOBAL_EXCEPTION_FLAGS=${LIBBID_GLOBAL_FLAGS}
    BID_BIG_ENDIAN=${LIBBID_BIG_ENDIAN})
# readtest prints int8 results as char and expects negative values, which plain char
# cannot hold on ARM Linux.
target_compile_options(readtest_obj PRIVATE -w -O0 -fsigned-char)
# readtest needs four functions that this library does not provide.
add_library(intel_helpers STATIC tests/intel_helpers.c)
target_compile_options(intel_helpers PRIVATE -w)
target_link_libraries(intel_helpers PUBLIC bid)
add_custom_command(OUTPUT intel_stubs.c
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/intel_stubs.py
        ${CMAKE_NM} "${SYMBOL_PREFIX}" intel_stubs.c $<TARGET_OBJECTS:readtest_obj> $<TARGET_FILE:bid> $<TARGET_FILE:intel_helpers>
    DEPENDS tests/intel_stubs.py bid intel_helpers readtest_obj $<TARGET_OBJECTS:readtest_obj>
    VERBATIM)
add_executable(readtest $<TARGET_OBJECTS:readtest_obj> ${CMAKE_CURRENT_BINARY_DIR}/intel_stubs.c)
target_link_libraries(readtest PRIVATE intel_helpers bid)
add_test(NAME intel COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/intel_run.py
    $<TARGET_FILE:readtest> ${INTEL}/readtest.in
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/intel_functions.txt)

# Optional: run every planned function's tests on Intel's own library.
set(INTEL_LIBBID "" CACHE FILEPATH "Intel's libbid.a, built in the same configuration")
if(INTEL_LIBBID)
    set(INTEL_SKIP "")
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
        set(INTEL_SKIP ${CMAKE_CURRENT_SOURCE_DIR}/tests/intel_skip_arm64.txt)
    endif()
    add_executable(readtest_intel $<TARGET_OBJECTS:readtest_obj>)
    target_link_libraries(readtest_intel PRIVATE ${INTEL_LIBBID} m)
    add_test(NAME intel_baseline COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/intel_run.py $<TARGET_FILE:readtest_intel>
        ${INTEL}/readtest.in ${CMAKE_CURRENT_SOURCE_DIR}/tests/intel_planned.txt ${INTEL_SKIP})
endif()
