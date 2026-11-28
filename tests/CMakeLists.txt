# ccplot_add_test(<name> <sources...>)
# Builds one test executable and registers it with ctest.
function(ccplot_add_test name)
    add_executable(${name} ${ARGN})
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(${name} PRIVATE ccplot ccplot_warnings)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

ccplot_add_test(test_version unit/test_version.c)
