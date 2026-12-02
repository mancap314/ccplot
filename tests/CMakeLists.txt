set(CCPLOT_TEST_OUTPUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/output)
file(MAKE_DIRECTORY ${CCPLOT_TEST_OUTPUT_DIR})

# ccplot_add_test(<name> <sources...>)
# Builds one test executable and registers it with ctest.
function(ccplot_add_test name)
    add_executable(${name} ${ARGN})
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/src)
    target_link_libraries(${name} PRIVATE ccplot ccplot_warnings)
    target_compile_definitions(${name} PRIVATE
        CCPLOT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
        CCPLOT_TEST_OUTPUT_DIR="${CCPLOT_TEST_OUTPUT_DIR}")
    add_test(NAME ${name} COMMAND ${name})
endfunction()

# Golden-image support library (tests/golden.h).
add_library(ccplot_golden STATIC golden.c)
target_link_libraries(ccplot_golden PRIVATE ccplot_warnings PUBLIC ccplot_imgio)
target_include_directories(ccplot_golden PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(ccplot_golden PRIVATE
    CCPLOT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
    CCPLOT_TEST_OUTPUT_DIR="${CCPLOT_TEST_OUTPUT_DIR}")

ccplot_add_test(test_version unit/test_version.c)
ccplot_add_test(test_deprecated unit/test_deprecated.c)
target_compile_definitions(test_version PRIVATE CCPLOT_PROJECT_VERSION="${PROJECT_VERSION}")
ccplot_add_test(test_chain unit/test_chain.c)
ccplot_add_test(test_frame unit/test_frame.c)
ccplot_add_test(test_csv unit/test_csv.c)
ccplot_add_test(test_datasets unit/test_datasets.c)
ccplot_add_test(test_lifetime unit/test_lifetime.c)
ccplot_add_test(test_plot unit/test_plot.c)
ccplot_add_test(test_eval unit/test_eval.c)
ccplot_add_test(test_expr unit/test_expr.c)
ccplot_add_test(test_group unit/test_group.c)
ccplot_add_test(test_stat unit/test_stat.c)
ccplot_add_test(test_rvalues unit/test_rvalues.c)
ccplot_add_test(test_position unit/test_position.c)
ccplot_add_test(test_scale unit/test_scale.c)
ccplot_add_test(test_theme unit/test_theme.c)
ccplot_add_test(test_layout unit/test_layout.c)

ccplot_add_test(test_image unit/test_image.c)
target_link_libraries(test_image PRIVATE ccplot_imgio)

ccplot_add_test(test_png unit/test_png.c)
target_link_libraries(test_png PRIVATE ccplot_imgio)

ccplot_add_test(test_simd unit/test_simd.c)
ccplot_add_test(test_thread unit/test_thread.c)
ccplot_add_test(test_stress unit/test_stress.c)
ccplot_add_test(test_canvas unit/test_canvas.c)
ccplot_add_test(test_dlist unit/test_dlist.c)
ccplot_add_test(test_svg unit/test_svg.c)
ccplot_add_test(test_pdf unit/test_pdf.c)
ccplot_add_test(test_ggsave unit/test_ggsave.c)
ccplot_add_test(test_docs unit/test_docs.c)
ccplot_add_test(test_path unit/test_path.c)
ccplot_add_test(test_raster unit/test_raster.c)
ccplot_add_test(test_color unit/test_color.c)
ccplot_add_test(test_fonts unit/test_fonts.c)
ccplot_add_test(test_text unit/test_text.c)
target_link_libraries(test_text PRIVATE ccplot_golden)
ccplot_add_test(test_shapes unit/test_shapes.c)
target_link_libraries(test_shapes PRIVATE ccplot_golden)
ccplot_add_test(test_raster_showcase unit/test_raster_showcase.c)
target_link_libraries(test_raster_showcase PRIVATE ccplot_golden)
ccplot_add_test(test_fill unit/test_fill.c)
target_link_libraries(test_fill PRIVATE ccplot_golden)
ccplot_add_test(test_stroke unit/test_stroke.c)
target_link_libraries(test_stroke PRIVATE ccplot_golden)

ccplot_add_test(test_golden unit/test_golden.c)
target_link_libraries(test_golden PRIVATE ccplot_golden)

ccplot_add_test(test_imgcmp unit/test_imgcmp.c)
target_link_libraries(test_imgcmp PRIVATE ccplot_imgio)
set_tests_properties(test_imgcmp PROPERTIES FIXTURES_SETUP imgcmp_pngs)

# imgdiff CLI smoke tests, on the PNGs written by test_imgcmp.
if(TARGET imgdiff)
    add_test(NAME imgdiff_match
             COMMAND imgdiff ${CCPLOT_TEST_OUTPUT_DIR}/imgcmp_a.png
                             ${CCPLOT_TEST_OUTPUT_DIR}/imgcmp_a.png)
    add_test(NAME imgdiff_within_tol
             COMMAND imgdiff ${CCPLOT_TEST_OUTPUT_DIR}/imgcmp_a.png
                             ${CCPLOT_TEST_OUTPUT_DIR}/imgcmp_b.png --tol 40)
    add_test(NAME imgdiff_differ
             COMMAND imgdiff ${CCPLOT_TEST_OUTPUT_DIR}/imgcmp_a.png
                             ${CCPLOT_TEST_OUTPUT_DIR}/imgcmp_b.png
                             --diff ${CCPLOT_TEST_OUTPUT_DIR}/imgcmp_ab.diff.png)
    # imgdiff exits 1 on "images differ"; anything else (2 = I/O error) fails.
    set_tests_properties(imgdiff_differ PROPERTIES
        PASS_REGULAR_EXPRESSION "^DIFFER: 1 / ")
    set_tests_properties(imgdiff_match imgdiff_within_tol imgdiff_differ
        PROPERTIES FIXTURES_REQUIRED imgcmp_pngs)
endif()

# Complete plots (golden images)
ccplot_add_test(test_geoms unit/test_geoms.c)
target_link_libraries(test_geoms PRIVATE ccplot_golden)
ccplot_add_test(test_gallery unit/test_gallery.c)
target_link_libraries(test_gallery PRIVATE ccplot_golden)
ccplot_add_test(test_themes unit/test_themes.c)
target_link_libraries(test_themes PRIVATE ccplot_golden)

# The basic example must run and write its PNGs.
if(TARGET ccplot_basic)
    add_test(NAME example_basic COMMAND ccplot_basic ${CCPLOT_TEST_OUTPUT_DIR})
endif()
# The SDL3 viewer renders one frame through SDL and reads it back
# (offscreen video driver, no display needed).
if(TARGET ccplot_sdl3_viewer)
    add_test(NAME example_sdl3_viewer
             COMMAND ccplot_sdl3_viewer --screenshot ${CCPLOT_TEST_OUTPUT_DIR}/sdl3_viewer.png)
    set_tests_properties(example_sdl3_viewer PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")
endif()

# The gallery runs, and docs/gallery is up to date with examples/gallery.c
# (regenerate with: cmake --build <dir> --target gallery_docs).
if(TARGET ccplot_gallery)
    set(_gallery_out ${CCPLOT_TEST_OUTPUT_DIR}/gallery)
    file(MAKE_DIRECTORY ${_gallery_out})
    add_test(NAME example_gallery
             COMMAND ccplot_gallery ${_gallery_out} ${PROJECT_SOURCE_DIR}/examples/gallery.c)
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
