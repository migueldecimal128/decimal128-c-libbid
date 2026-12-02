# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20)
project(decimal128_c_libbid C)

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
# Refuse the other seven configurations until they exist, rather than build a
# library with the wrong prototypes.
if(LIBBID_CALL_BY_REF OR LIBBID_GLOBAL_RND OR LIBBID_GLOBAL_FLAGS)
    message(FATAL_ERROR "Only configuration 000 is implemented so far")
endif()

# The engine is compiled directly into libbid.a, so the library is one
# self-contained archive.
set(ENGINE ${CMAKE_CURRENT_SOURCE_DIR}/engine)
file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS ${ENGINE}/primitive/src/*.c ${ENGINE}/core/src/*.c)
add_library(engine OBJECT ${ENGINE_SOURCES})
add_library(bid STATIC src/bid128_add.c $<TARGET_OBJECTS:engine>)
target_compile_options(bid PRIVATE -Wall -Wextra)
foreach(t engine bid)
    set_target_properties(${t} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(${t} PRIVATE ${ENGINE}/core/include ${ENGINE}/primitive/include)
    target_compile_options(${t} PRIVATE -fwrapv) # the engine relies on wrapping arithmetic
    target_compile_definitions(${t} PRIVATE VERIFY_ENABLED=$<CONFIG:Debug>)
endforeach()
target_link_libraries(bid PUBLIC m)

enable_testing()
add_executable(test_add tests/test_add.c)
target_compile_options(test_add PRIVATE -Wall -Wextra)
target_link_libraries(test_add PRIVATE bid)
add_test(NAME test_add COMMAND test_add)
