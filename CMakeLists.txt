cmake_minimum_required(VERSION 3.21)

project(cyplot
    VERSION 0.2.0
    DESCRIPTION "ggplot2-style grammar-of-graphics plotting in pure C11"
    LANGUAGES C)

option(CYPLOT_BUILD_TESTS "Build cyplot tests"           ${PROJECT_IS_TOP_LEVEL})
option(CYPLOT_INSTALL     "Generate install rules (library, header, CMake package, pkg-config)" ${PROJECT_IS_TOP_LEVEL})
option(CYPLOT_BUILD_TOOLS "Build developer tools"        ${PROJECT_IS_TOP_LEVEL})
option(CYPLOT_BUILD_EXAMPLES "Build the examples"         ${PROJECT_IS_TOP_LEVEL})
option(CYPLOT_WERROR      "Treat compiler warnings as errors" OFF)
option(CYPLOT_SANITIZE    "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(CYPLOT_TSAN        "Build with ThreadSanitizer (gcc / clang, not with CYPLOT_SANITIZE)" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# --- Sanitizers (applied to every target, including tests) ------------------
if(CYPLOT_SANITIZE)
    if(MSVC)
        # MSVC supports ASan only (no UBSan).
        add_compile_options(/fsanitize=address /Zi)
        message(STATUS "cyplot: AddressSanitizer enabled (MSVC)")
    elseif(MINGW)
        message(WARNING "cyplot: sanitizers are not supported by MinGW; CYPLOT_SANITIZE ignored")
    else()
        set(_cyplot_san -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
        add_compile_options(${_cyplot_san})
        add_link_options(${_cyplot_san})
        message(STATUS "cyplot: AddressSanitizer + UBSan enabled")
    endif()
endif()
if(CYPLOT_TSAN)
    if(MSVC OR MINGW)
        message(WARNING "cyplot: ThreadSanitizer needs gcc or clang on Linux or macOS; CYPLOT_TSAN ignored")
    else()
        set(_cyplot_tsan -fsanitize=thread -fno-omit-frame-pointer -g)
        add_compile_options(${_cyplot_tsan})
        add_link_options(${_cyplot_tsan})
        message(STATUS "cyplot: ThreadSanitizer enabled")
    endif()
endif()

# --- Warning flags (applied to our own code only, never to third_party) ----
add_library(cyplot_warnings INTERFACE)
if(MSVC)
    target_compile_options(cyplot_warnings INTERFACE
        /W4
        /wd4996                     # "unsafe" CRT functions (fopen etc.)
        /wd4100                     # unreferenced parameter (as -Wno-unused-parameter)
        $<$<BOOL:${CYPLOT_WERROR}>:/WX>)
    target_compile_definitions(cyplot_warnings INTERFACE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(cyplot_warnings INTERFACE
        -Wall -Wextra -Wpedantic
        -Wshadow
        -Wstrict-prototypes
        -Wmissing-prototypes
        -Wpointer-arith
        -Wvla                       # MSVC has no VLAs: forbid them everywhere
        -Wno-unused-parameter       # callbacks/vtables have unused params by design
        $<$<BOOL:${CYPLOT_WERROR}>:-Werror>)
    if(CMAKE_C_COMPILER_ID MATCHES "Clang")
        # $(obj) / ->$$ are part of the fluent API
        target_compile_options(cyplot_warnings INTERFACE -Wno-dollar-in-identifier-extension)
    endif()
endif()

# --- Third-party (stb): SYSTEM include so our warning flags don't apply -----
add_library(cyplot_stb INTERFACE)
target_include_directories(cyplot_stb SYSTEM INTERFACE ${PROJECT_SOURCE_DIR}/third_party/stb)

# --- Library ----------------------------------------------------------------
file(GLOB_RECURSE CYPLOT_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/src/*.c)

# Embedded fonts: bin2c (a host tool) turns the TTFs into a C source file.
add_executable(cyplot_bin2c tools/bin2c.c)
set(CYPLOT_FONT_DIR ${PROJECT_SOURCE_DIR}/assets/fonts)
set(CYPLOT_FONTS_C ${PROJECT_BINARY_DIR}/generated/fonts_data.c)
add_custom_command(
    OUTPUT ${CYPLOT_FONTS_C}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${PROJECT_BINARY_DIR}/generated
    COMMAND cyplot_bin2c ${CYPLOT_FONTS_C}
            cy_font_sans_regular     ${CYPLOT_FONT_DIR}/LiberationSans-Regular.ttf
            cy_font_sans_bold        ${CYPLOT_FONT_DIR}/LiberationSans-Bold.ttf
            cy_font_sans_italic      ${CYPLOT_FONT_DIR}/LiberationSans-Italic.ttf
            cy_font_sans_bold_italic ${CYPLOT_FONT_DIR}/LiberationSans-BoldItalic.ttf
    DEPENDS cyplot_bin2c
            ${CYPLOT_FONT_DIR}/LiberationSans-Regular.ttf
            ${CYPLOT_FONT_DIR}/LiberationSans-Bold.ttf
            ${CYPLOT_FONT_DIR}/LiberationSans-Italic.ttf
            ${CYPLOT_FONT_DIR}/LiberationSans-BoldItalic.ttf
    COMMENT "Embedding Liberation Sans fonts"
    VERBATIM)

include(GNUInstallDirs)
add_library(cyplot STATIC ${CYPLOT_SOURCES} ${CYPLOT_FONTS_C})
add_library(cyplot::cyplot ALIAS cyplot)
target_include_directories(cyplot
    PUBLIC  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE ${PROJECT_SOURCE_DIR}/src)
# build-only helpers: not part of the installed package
target_link_libraries(cyplot PRIVATE $<BUILD_INTERFACE:cyplot_warnings> $<BUILD_INTERFACE:cyplot_stb>)
if(NOT MSVC)
    # No fused multiply-add contraction: keeps rendering bit-identical across
    # compilers/CPUs so golden images match (clang contracts by default).
    target_compile_options(cyplot PRIVATE -ffp-contract=off)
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
    target_link_libraries(cyplot PUBLIC Threads::Threads)
endif()
if(NOT MSVC)
    find_library(CYPLOT_LIBM m)
    if(CYPLOT_LIBM)
        # by name, so that the installed package does not carry this path
        target_link_libraries(cyplot PUBLIC m)
    endif()
endif()

# --- Install: library, header, licences, CMake package, pkg-config ----------
if(CYPLOT_INSTALL)
    include(CMakePackageConfigHelpers)
    install(TARGETS cyplot EXPORT cyplotTargets
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES include/cyplot.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
    install(FILES assets/fonts/LICENSE DESTINATION ${CMAKE_INSTALL_DOCDIR} RENAME LICENSE.LiberationSans)
    install(FILES third_party/stb/LICENSE DESTINATION ${CMAKE_INSTALL_DOCDIR} RENAME LICENSE.stb)

    set(CYPLOT_CMAKE_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/cyplot)
    install(EXPORT cyplotTargets NAMESPACE cyplot:: DESTINATION ${CYPLOT_CMAKE_DIR})
    configure_package_config_file(cmake/cyplotConfig.cmake.in
        ${PROJECT_BINARY_DIR}/cyplotConfig.cmake INSTALL_DESTINATION ${CYPLOT_CMAKE_DIR})
    # docs/compatibility.md: source compatible within a major version from
    # 1.0; before 1.0, within a minor version
    if(PROJECT_VERSION_MAJOR EQUAL 0)
        set(_cyplot_compat SameMinorVersion)
    else()
        set(_cyplot_compat SameMajorVersion)
    endif()
    write_basic_package_version_file(${PROJECT_BINARY_DIR}/cyplotConfigVersion.cmake
        COMPATIBILITY ${_cyplot_compat})
    install(FILES ${PROJECT_BINARY_DIR}/cyplotConfig.cmake ${PROJECT_BINARY_DIR}/cyplotConfigVersion.cmake
            DESTINATION ${CYPLOT_CMAKE_DIR})

    # pkg-config: relocatable (paths relative to the .pc file). The library
    # is static, so its own dependencies go in Libs.
    set(CYPLOT_PC_DIR ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
    string(REGEX REPLACE "[^/]+" ".." CYPLOT_PC_PREFIX_REL "${CYPLOT_PC_DIR}") # lib/pkgconfig -> ../..
    if(WIN32)
        set(CYPLOT_PC_LIBS "")
    else()
        set(CYPLOT_PC_LIBS "-lm -pthread")
    endif()
    configure_file(cmake/cyplot.pc.in ${PROJECT_BINARY_DIR}/cyplot.pc @ONLY)
    install(FILES ${PROJECT_BINARY_DIR}/cyplot.pc DESTINATION ${CYPLOT_PC_DIR})
endif()

# --- Tools (imgdiff, PNG I/O helpers shared with tests) ---------------------
if(CYPLOT_BUILD_TOOLS OR CYPLOT_BUILD_TESTS)
    add_subdirectory(tools)
endif()

# --- Examples ---------------------------------------------------------------
if(CYPLOT_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

# --- Tests ------------------------------------------------------------------
if(CYPLOT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
