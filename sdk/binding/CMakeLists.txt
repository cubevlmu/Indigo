file(GLOB binding_sources CONFIGURE_DEPENDS "*.cpp")
add_executable(IndigoBind ${binding_sources})
target_link_libraries(IndigoBind PRIVATE indigo_version IdCommon)
