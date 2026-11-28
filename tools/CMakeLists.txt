# ccplot_imgio: PNG read/write + image comparison for tools and tests.
# (Never part of libccplot.)
add_library(ccplot_stbimpl OBJECT stb_impl.c)
target_link_libraries(ccplot_stbimpl PRIVATE ccplot_stb)
if(MSVC)
    target_compile_definitions(ccplot_stbimpl PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_library(ccplot_imgio STATIC imgcmp.c $<TARGET_OBJECTS:ccplot_stbimpl>)
target_include_directories(ccplot_imgio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ccplot_imgio PRIVATE ccplot_warnings PUBLIC ccplot_stb)
if(CCPLOT_LIBM)
    target_link_libraries(ccplot_imgio PUBLIC ${CCPLOT_LIBM})
endif()

if(CCPLOT_BUILD_TOOLS)
    add_executable(imgdiff imgdiff.c)
    target_link_libraries(imgdiff PRIVATE ccplot_imgio ccplot_warnings)
endif()
