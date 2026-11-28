# Examples. basic: PNG output only. sdl3_viewer: needs SDL3 (find_package).
add_executable(ccplot_basic basic.c)
target_link_libraries(ccplot_basic PRIVATE ccplot ccplot_warnings)
set_target_properties(ccplot_basic PROPERTIES OUTPUT_NAME basic)
