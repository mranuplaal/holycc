cmake_minimum_required(VERSION 3.20)

project(holycc
    VERSION 0.1.0
    DESCRIPTION "A small HolyC-subset compiler targeting x86-64 Linux via NASM"
    LANGUAGES CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# libholyc is authored in HolyC and embedded into the compiler, so every
# program is compiled against the same standard library.
set(HOLYCC_LIB_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/lib/libholyc.HC)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${HOLYCC_LIB_SOURCE})
file(READ ${HOLYCC_LIB_SOURCE} HOLYCC_LIB_TEXT)
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/libholyc_source.hpp.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/libholyc_source.hpp
    @ONLY)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

add_library(holycc_core STATIC
    src/diag.cpp
    src/lexer.cpp
    src/parser.cpp
    src/codegen.cpp
    src/preprocessor.cpp)

target_include_directories(holycc_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

add_executable(holycc src/main.cpp)
target_link_libraries(holycc PRIVATE holycc_core)
target_include_directories(holycc PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set(HOLYCC_WARNINGS -Wall -Wextra -Wpedantic -Wshadow)
    target_compile_options(holycc_core PRIVATE ${HOLYCC_WARNINGS})
    target_compile_options(holycc PRIVATE ${HOLYCC_WARNINGS})
endif()

if(BUILD_TESTING)
    add_executable(holycc_tests
        tests/test_main.cpp
        tests/test_lexer.cpp
        tests/test_parser.cpp)
    target_link_libraries(holycc_tests PRIVATE holycc_core)
    target_include_directories(holycc_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)

    add_test(NAME unit COMMAND holycc_tests)

    if(UNIX)
        add_test(NAME e2e
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e.sh
                    $<TARGET_FILE:holycc>
                    ${CMAKE_CURRENT_SOURCE_DIR}/examples)
    endif()
endif()

install(TARGETS holycc RUNTIME DESTINATION bin)
