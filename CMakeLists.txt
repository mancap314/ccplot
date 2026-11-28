cmake_minimum_required(VERSION 3.21)

project(ccplot
    VERSION 0.0.1
    DESCRIPTION "ggplot2-style grammar-of-graphics plotting in pure C11"
    LANGUAGES C)

option(CCPLOT_BUILD_TESTS "Build ccplot tests"           ${PROJECT_IS_TOP_LEVEL})
option(CCPLOT_BUILD_TOOLS "Build developer tools"        ${PROJECT_IS_TOP_LEVEL})
option(CCPLOT_WERROR      "Treat compiler warnings as errors" OFF)
option(CCPLOT_SANITIZE    "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# --- Sanitizers (applied to every target, including tests) ------------------
if(CCPLOT_SANITIZE)
    if(MSVC)
        # MSVC supports ASan only (no UBSan).
        add_compile_options(/fsanitize=address /Zi)
        message(STATUS "ccplot: AddressSanitizer enabled (MSVC)")
    elseif(MINGW)
        message(WARNING "ccplot: sanitizers are not supported by MinGW; CCPLOT_SANITIZE ignored")
    else()
        set(_ccplot_san -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
        add_compile_options(${_ccplot_san})
        add_link_options(${_ccplot_san})
        message(STATUS "ccplot: AddressSanitizer + UBSan enabled")
    endif()
endif()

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

# --- Third-party (stb): SYSTEM include so our warning flags don't apply -----
add_library(ccplot_stb INTERFACE)
target_include_directories(ccplot_stb SYSTEM INTERFACE ${PROJECT_SOURCE_DIR}/third_party/stb)

# --- Library ----------------------------------------------------------------
file(GLOB_RECURSE CCPLOT_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/src/*.c)

add_library(ccplot STATIC ${CCPLOT_SOURCES})
add_library(ccplot::ccplot ALIAS ccplot)
target_include_directories(ccplot
    PUBLIC  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(ccplot PRIVATE ccplot_warnings ccplot_stb)
if(NOT MSVC)
    # No fused multiply-add contraction: keeps rendering bit-identical across
    # compilers/CPUs so golden images match (clang contracts by default).
    target_compile_options(ccplot PRIVATE -ffp-contract=off)
endif()
if(NOT MSVC)
    find_library(CCPLOT_LIBM m)
    if(CCPLOT_LIBM)
        target_link_libraries(ccplot PUBLIC ${CCPLOT_LIBM})
    endif()
endif()

# --- Tools (imgdiff, PNG I/O helpers shared with tests) ---------------------
if(CCPLOT_BUILD_TOOLS OR CCPLOT_BUILD_TESTS)
    add_subdirectory(tools)
endif()

# --- Tests ------------------------------------------------------------------
if(CCPLOT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
