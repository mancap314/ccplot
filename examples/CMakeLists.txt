# Examples. basic: PNG output only. sdl3_viewer: needs SDL3 (find_package).
add_executable(ccplot_basic basic.c)
target_link_libraries(ccplot_basic PRIVATE ccplot ccplot_warnings)
set_target_properties(ccplot_basic PROPERTIES OUTPUT_NAME basic)

# SDL3 viewer: only when SDL3 is available (e.g. -DSDL3_DIR=<SDL3>/cmake).
find_package(SDL3 CONFIG QUIET)
if(SDL3_FOUND)
    add_executable(ccplot_sdl3_viewer sdl3_viewer.c)
    target_link_libraries(ccplot_sdl3_viewer PRIVATE ccplot ccplot_warnings SDL3::SDL3)
    set_target_properties(ccplot_sdl3_viewer PROPERTIES OUTPUT_NAME sdl3_viewer)
    if(WIN32)
        # copy SDL3.dll next to the executable
        add_custom_command(TARGET ccplot_sdl3_viewer POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:ccplot_sdl3_viewer>)
    endif()
    message(STATUS "ccplot: building the SDL3 viewer example")
else()
    message(STATUS "ccplot: SDL3 not found, skipping the SDL3 viewer example")
endif()

# Gallery: renders docs/gallery/*.png and docs/gallery/README.md.
add_executable(ccplot_gallery gallery.c)
target_link_libraries(ccplot_gallery PRIVATE ccplot ccplot_warnings)
set_target_properties(ccplot_gallery PROPERTIES OUTPUT_NAME gallery)
add_custom_target(gallery_docs
    COMMAND ccplot_gallery ${PROJECT_SOURCE_DIR}/docs/gallery ${CMAKE_CURRENT_SOURCE_DIR}/gallery.c
    COMMENT "Regenerating docs/gallery"
    VERBATIM)
