# Examples. basic: PNG output only. sdl3_viewer: needs SDL3 (find_package).
add_executable(cyplot_basic basic.c)
target_link_libraries(cyplot_basic PRIVATE cyplot cyplot_warnings)
cyplot_copy_runtime_dlls(cyplot_basic)
set_target_properties(cyplot_basic PROPERTIES OUTPUT_NAME basic)

# SDL3 viewer: only when SDL3 is available (e.g. -DSDL3_DIR=<SDL3>/cmake).
find_package(SDL3 CONFIG QUIET)
if(SDL3_FOUND)
    add_executable(cyplot_sdl3_viewer sdl3_viewer.c)
    target_link_libraries(cyplot_sdl3_viewer PRIVATE cyplot cyplot_warnings SDL3::SDL3)
    cyplot_copy_runtime_dlls(cyplot_sdl3_viewer)
    set_target_properties(cyplot_sdl3_viewer PROPERTIES OUTPUT_NAME sdl3_viewer)
    if(WIN32)
        # copy SDL3.dll next to the executable
        add_custom_command(TARGET cyplot_sdl3_viewer POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:cyplot_sdl3_viewer>)
    endif()
    message(STATUS "cyplot: building the SDL3 viewer example")
else()
    message(STATUS "cyplot: SDL3 not found, skipping the SDL3 viewer example")
endif()

# Gallery: renders docs/gallery/*.png and docs/gallery/README.md.
add_executable(cyplot_gallery gallery.c)
target_link_libraries(cyplot_gallery PRIVATE cyplot cyplot_warnings)
cyplot_copy_runtime_dlls(cyplot_gallery)
set_target_properties(cyplot_gallery PROPERTIES OUTPUT_NAME gallery)
add_custom_target(gallery_docs
    COMMAND cyplot_gallery ${PROJECT_SOURCE_DIR}/docs/gallery ${CMAKE_CURRENT_SOURCE_DIR}/gallery.c
    COMMENT "Regenerating docs/gallery"
    VERBATIM)
