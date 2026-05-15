file(GLOB_RECURSE standardlib_sources CONFIGURE_DEPENDS "src/indigo/*.cpp")
add_library(IdStdLib STATIC ${standardlib_sources})

target_include_directories(IdStdLib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(IdStdLib PUBLIC IdRuntime)
set_target_properties(IdStdLib PROPERTIES POSITION_INDEPENDENT_CODE ON)
