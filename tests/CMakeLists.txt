set(CYPLOT_TEST_OUTPUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/output)
file(MAKE_DIRECTORY ${CYPLOT_TEST_OUTPUT_DIR})

# cyplot_add_test(<name> <sources...>)
# Builds one test executable and registers it with ctest.
function(cyplot_add_test name)
    add_executable(${name} ${ARGN})
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/src)
    target_link_libraries(${name} PRIVATE cyplot_internal cyplot_warnings)
    target_compile_definitions(${name} PRIVATE
        CYPLOT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
        CYPLOT_TEST_OUTPUT_DIR="${CYPLOT_TEST_OUTPUT_DIR}")
    add_test(NAME ${name} COMMAND ${name})
endfunction()

# Golden-image support library (tests/golden.h).
add_library(cyplot_golden STATIC golden.c)
target_link_libraries(cyplot_golden PRIVATE cyplot_warnings PUBLIC cyplot_imgio)
target_include_directories(cyplot_golden PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(cyplot_golden PRIVATE
    CYPLOT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
    CYPLOT_TEST_OUTPUT_DIR="${CYPLOT_TEST_OUTPUT_DIR}")

# The code examples of the README and the reference, compiled and run
# (tools/doc_examples.c turns their ```c blocks into a program).
add_executable(cyplot_doc_examples_gen ${PROJECT_SOURCE_DIR}/tools/doc_examples.c)
set(_doc_md README.md docs/reference.md)
set(_doc_deps)
foreach(_md ${_doc_md})
    list(APPEND _doc_deps ${PROJECT_SOURCE_DIR}/${_md})
endforeach()
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/doc_examples.c
    COMMAND cyplot_doc_examples_gen ${CMAKE_CURRENT_BINARY_DIR}/doc_examples.c ${PROJECT_SOURCE_DIR} ${_doc_md}
    DEPENDS cyplot_doc_examples_gen ${_doc_deps}
    COMMENT "Extracting the documentation's code examples"
    VERBATIM)
add_executable(test_doc_examples ${CMAKE_CURRENT_BINARY_DIR}/doc_examples.c)
target_link_libraries(test_doc_examples PRIVATE cyplot cyplot_warnings)
# compile-only snippets declare variables they never use
if(MSVC)
    target_compile_options(test_doc_examples PRIVATE /wd4189 /wd4101)
else()
    target_compile_options(test_doc_examples PRIVATE -Wno-unused-variable)
endif()
add_test(NAME test_doc_examples COMMAND test_doc_examples WORKING_DIRECTORY ${CYPLOT_TEST_OUTPUT_DIR})
if(COMMAND cyplot_copy_runtime_dlls)
    cyplot_copy_runtime_dlls(test_doc_examples)
endif()

cyplot_add_test(test_version unit/test_version.c)
cyplot_add_test(test_deprecated unit/test_deprecated.c)
target_compile_definitions(test_version PRIVATE CYPLOT_PROJECT_VERSION="${PROJECT_VERSION}")
cyplot_add_test(test_chain unit/test_chain.c)
cyplot_add_test(test_frame unit/test_frame.c)
cyplot_add_test(test_csv unit/test_csv.c)
cyplot_add_test(test_datasets unit/test_datasets.c)
cyplot_add_test(test_lifetime unit/test_lifetime.c)
cyplot_add_test(test_plot unit/test_plot.c)
cyplot_add_test(test_errors unit/test_errors.c)
cyplot_add_test(test_eval unit/test_eval.c)
cyplot_add_test(test_expr unit/test_expr.c)
cyplot_add_test(test_group unit/test_group.c)
cyplot_add_test(test_stat unit/test_stat.c)
cyplot_add_test(test_rvalues unit/test_rvalues.c)
cyplot_add_test(test_position unit/test_position.c)
cyplot_add_test(test_scale unit/test_scale.c)
cyplot_add_test(test_theme unit/test_theme.c)
cyplot_add_test(test_layout unit/test_layout.c)

cyplot_add_test(test_image unit/test_image.c)
target_link_libraries(test_image PRIVATE cyplot_imgio)

cyplot_add_test(test_png unit/test_png.c)
target_link_libraries(test_png PRIVATE cyplot_imgio)

cyplot_add_test(test_simd unit/test_simd.c)
cyplot_add_test(test_thread unit/test_thread.c)
cyplot_add_test(test_stress unit/test_stress.c)
cyplot_add_test(test_canvas unit/test_canvas.c)
cyplot_add_test(test_dlist unit/test_dlist.c)
cyplot_add_test(test_svg unit/test_svg.c)
cyplot_add_test(test_pdf unit/test_pdf.c)
cyplot_add_test(test_ggsave unit/test_ggsave.c)
cyplot_add_test(test_docs unit/test_docs.c)
cyplot_add_test(test_path unit/test_path.c)
cyplot_add_test(test_raster unit/test_raster.c)
cyplot_add_test(test_color unit/test_color.c)
cyplot_add_test(test_fonts unit/test_fonts.c)
cyplot_add_test(test_text unit/test_text.c)
target_link_libraries(test_text PRIVATE cyplot_golden)
cyplot_add_test(test_shapes unit/test_shapes.c)
target_link_libraries(test_shapes PRIVATE cyplot_golden)
cyplot_add_test(test_raster_showcase unit/test_raster_showcase.c)
target_link_libraries(test_raster_showcase PRIVATE cyplot_golden)
cyplot_add_test(test_fill unit/test_fill.c)
target_link_libraries(test_fill PRIVATE cyplot_golden)
cyplot_add_test(test_stroke unit/test_stroke.c)
target_link_libraries(test_stroke PRIVATE cyplot_golden)

cyplot_add_test(test_golden unit/test_golden.c)
target_link_libraries(test_golden PRIVATE cyplot_golden)

cyplot_add_test(test_imgcmp unit/test_imgcmp.c)
target_link_libraries(test_imgcmp PRIVATE cyplot_imgio)
set_tests_properties(test_imgcmp PROPERTIES FIXTURES_SETUP imgcmp_pngs)

# imgdiff CLI smoke tests, on the PNGs written by test_imgcmp.
if(TARGET imgdiff)
    add_test(NAME imgdiff_match
             COMMAND imgdiff ${CYPLOT_TEST_OUTPUT_DIR}/imgcmp_a.png
                             ${CYPLOT_TEST_OUTPUT_DIR}/imgcmp_a.png)
    add_test(NAME imgdiff_within_tol
             COMMAND imgdiff ${CYPLOT_TEST_OUTPUT_DIR}/imgcmp_a.png
                             ${CYPLOT_TEST_OUTPUT_DIR}/imgcmp_b.png --tol 40)
    add_test(NAME imgdiff_differ
             COMMAND imgdiff ${CYPLOT_TEST_OUTPUT_DIR}/imgcmp_a.png
                             ${CYPLOT_TEST_OUTPUT_DIR}/imgcmp_b.png
                             --diff ${CYPLOT_TEST_OUTPUT_DIR}/imgcmp_ab.diff.png)
    # imgdiff exits 1 on "images differ"; anything else (2 = I/O error) fails.
    set_tests_properties(imgdiff_differ PROPERTIES
        PASS_REGULAR_EXPRESSION "^DIFFER: 1 / ")
    set_tests_properties(imgdiff_match imgdiff_within_tol imgdiff_differ
        PROPERTIES FIXTURES_REQUIRED imgcmp_pngs)
endif()

# Complete plots (golden images)
cyplot_add_test(test_geoms unit/test_geoms.c)
target_link_libraries(test_geoms PRIVATE cyplot_golden)
cyplot_add_test(test_gallery unit/test_gallery.c)
target_link_libraries(test_gallery PRIVATE cyplot_golden)
cyplot_add_test(test_themes unit/test_themes.c)
target_link_libraries(test_themes PRIVATE cyplot_golden)

# The basic example must run and write its PNGs.
if(TARGET cyplot_basic)
    add_test(NAME example_basic COMMAND cyplot_basic ${CYPLOT_TEST_OUTPUT_DIR})
endif()
# The SDL3 viewer renders one frame through SDL and reads it back
# (offscreen video driver, no display needed).
if(TARGET cyplot_sdl3_viewer)
    add_test(NAME example_sdl3_viewer
             COMMAND cyplot_sdl3_viewer --screenshot ${CYPLOT_TEST_OUTPUT_DIR}/sdl3_viewer.png)
    set_tests_properties(example_sdl3_viewer PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")
endif()

# The gallery runs, and docs/gallery is up to date with examples/gallery.c
# (regenerate with: cmake --build <dir> --target gallery_docs).
if(TARGET cyplot_gallery)
    set(_gallery_out ${CYPLOT_TEST_OUTPUT_DIR}/gallery)
    file(MAKE_DIRECTORY ${_gallery_out})
    add_test(NAME example_gallery
             COMMAND cyplot_gallery ${_gallery_out} ${PROJECT_SOURCE_DIR}/examples/gallery.c)
    set_tests_properties(example_gallery PROPERTIES FIXTURES_SETUP gallery)
    add_test(NAME gallery_docs_page
             COMMAND ${CMAKE_COMMAND} -E compare_files --ignore-eol
                     ${PROJECT_SOURCE_DIR}/docs/gallery/README.md ${_gallery_out}/README.md)
    set_tests_properties(gallery_docs_page PROPERTIES FIXTURES_REQUIRED gallery)
    file(GLOB _gallery_pngs CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/docs/gallery/*.png)
    foreach(_png ${_gallery_pngs})
        get_filename_component(_n ${_png} NAME_WE)
        add_test(NAME gallery_docs_${_n}
                 COMMAND imgdiff ${_png} ${_gallery_out}/${_n}.png --tol 2)
        set_tests_properties(gallery_docs_${_n} PROPERTIES FIXTURES_REQUIRED gallery)
    endforeach()
endif()
