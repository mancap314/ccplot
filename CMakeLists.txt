cmake_minimum_required(VERSION 3.21)

project(ccplot
    VERSION 0.0.1
    DESCRIPTION "ggplot2-style grammar-of-graphics plotting in pure C11"
    LANGUAGES C)

option(CCPLOT_BUILD_TESTS "Build ccplot tests"           ${PROJECT_IS_TOP_LEVEL})
option(CCPLOT_BUILD_TOOLS "Build developer tools"        ${PROJECT_IS_TOP_LEVEL})
option(CCPLOT_WERROR      "Treat compiler warnings as errors" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# --- Warning flags (applied to our own code only, never to third_party) ----
add_library(ccplot_warnings INTERFACE)
if(MSVC)
    target_compile_options(ccplot_warnings INTERFACE
        /W4
        /wd4996                     # "unsafe" CRT functions (fopen etc.)
        $<$<BOOL:${CCPLOT_WERROR}>:/WX>)
    target_compile_definitions(ccplot_warnings INTERFACE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(ccplot_warnings INTERFACE
        -Wall -Wextra -Wpedantic
        -Wshadow
        -Wstrict-prototypes
        -Wmissing-prototypes
        -Wpointer-arith
        -Wvla                       # MSVC has no VLAs: forbid them everywhere
        -Wno-unused-parameter       # callbacks/vtables have unused params by design
        $<$<BOOL:${CCPLOT_WERROR}>:-Werror>)
endif()

# --- Library ----------------------------------------------------------------
file(GLOB_RECURSE CCPLOT_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/src/*.c)

add_library(ccplot STATIC ${CCPLOT_SOURCES})
add_library(ccplot::ccplot ALIAS ccplot)
target_include_directories(ccplot
    PUBLIC  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(ccplot PRIVATE ccplot_warnings)
if(NOT MSVC)
    find_library(CCPLOT_LIBM m)
    if(CCPLOT_LIBM)
        target_link_libraries(ccplot PUBLIC ${CCPLOT_LIBM})
    endif()
endif()
