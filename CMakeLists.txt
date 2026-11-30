cmake_minimum_required(VERSION 3.21)

project(ccplot
    VERSION 0.1.0
    DESCRIPTION "ggplot2-style grammar-of-graphics plotting in pure C11"
    LANGUAGES C)

option(CCPLOT_BUILD_TESTS "Build ccplot tests"           ${PROJECT_IS_TOP_LEVEL})
option(CCPLOT_BUILD_TOOLS "Build developer tools"        ${PROJECT_IS_TOP_LEVEL})
option(CCPLOT_BUILD_EXAMPLES "Build the examples"         ${PROJECT_IS_TOP_LEVEL})
option(CCPLOT_WERROR      "Treat compiler warnings as errors" OFF)
option(CCPLOT_SANITIZE    "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(CCPLOT_TSAN        "Build with ThreadSanitizer (gcc / clang, not with CCPLOT_SANITIZE)" OFF)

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
if(CCPLOT_TSAN)
    if(MSVC OR MINGW)
        message(WARNING "ccplot: ThreadSanitizer needs gcc or clang on Linux or macOS; CCPLOT_TSAN ignored")
    else()
        set(_ccplot_tsan -fsanitize=thread -fno-omit-frame-pointer -g)
        add_compile_options(${_ccplot_tsan})
        add_link_options(${_ccplot_tsan})
        message(STATUS "ccplot: ThreadSanitizer enabled")
    endif()
endif()

# --- Warning flags (applied to our own code only, never to third_party) ----
add_library(ccplot_warnings INTERFACE)
if(MSVC)
    target_compile_options(ccplot_warnings INTERFACE
        /W4
        /wd4996                     # "unsafe" CRT functions (fopen etc.)
        /wd4100                     # unreferenced parameter (as -Wno-unused-parameter)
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
    if(CMAKE_C_COMPILER_ID MATCHES "Clang")
        # $(obj) / ->$$ are part of the fluent API
        target_compile_options(ccplot_warnings INTERFACE -Wno-dollar-in-identifier-extension)
    endif()
endif()

# --- Third-party (stb): SYSTEM include so our warning flags don't apply -----
add_library(ccplot_stb INTERFACE)
target_include_directories(ccplot_stb SYSTEM INTERFACE ${PROJECT_SOURCE_DIR}/third_party/stb)

# --- Library ----------------------------------------------------------------
file(GLOB_RECURSE CCPLOT_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/src/*.c)

# Embedded fonts: bin2c (a host tool) turns the TTFs into a C source file.
add_executable(ccplot_bin2c tools/bin2c.c)
set(CCPLOT_FONT_DIR ${PROJECT_SOURCE_DIR}/assets/fonts)
set(CCPLOT_FONTS_C ${PROJECT_BINARY_DIR}/generated/fonts_data.c)
add_custom_command(
    OUTPUT ${CCPLOT_FONTS_C}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${PROJECT_BINARY_DIR}/generated
    COMMAND ccplot_bin2c ${CCPLOT_FONTS_C}
            cc_font_sans_regular     ${CCPLOT_FONT_DIR}/LiberationSans-Regular.ttf
            cc_font_sans_bold        ${CCPLOT_FONT_DIR}/LiberationSans-Bold.ttf
            cc_font_sans_italic      ${CCPLOT_FONT_DIR}/LiberationSans-Italic.ttf
            cc_font_sans_bold_italic ${CCPLOT_FONT_DIR}/LiberationSans-BoldItalic.ttf
    DEPENDS ccplot_bin2c
            ${CCPLOT_FONT_DIR}/LiberationSans-Regular.ttf
            ${CCPLOT_FONT_DIR}/LiberationSans-Bold.ttf
            ${CCPLOT_FONT_DIR}/LiberationSans-Italic.ttf
            ${CCPLOT_FONT_DIR}/LiberationSans-BoldItalic.ttf
    COMMENT "Embedding Liberation Sans fonts"
    VERBATIM)

add_library(ccplot STATIC ${CCPLOT_SOURCES} ${CCPLOT_FONTS_C})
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
if(MINGW AND CMAKE_C_COMPILER_ID STREQUAL "GNU")
    # MinGW gcc keeps the stack 16-byte aligned but spills AVX registers with
    # aligned moves (gcc bug 54412): have the assembler use unaligned ones.
    set_source_files_properties(${PROJECT_SOURCE_DIR}/src/raster/simd_avx2.c
        ${PROJECT_SOURCE_DIR}/src/stat/kde_avx2.c PROPERTIES COMPILE_OPTIONS "-Wa,-muse-unaligned-vector-move")
endif()
if(NOT WIN32)
    # the render thread pool (runtime/thread.c) uses POSIX threads
    set(THREADS_PREFER_PTHREAD_FLAG ON)
    find_package(Threads REQUIRED)
    target_link_libraries(ccplot PUBLIC Threads::Threads)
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

# --- Examples ---------------------------------------------------------------
if(CCPLOT_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

# --- Tests ------------------------------------------------------------------
if(CCPLOT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
