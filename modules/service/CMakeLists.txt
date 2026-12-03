if(INDIGO_BUILD_RPC)
  file(GLOB_RECURSE service_sources CONFIGURE_DEPENDS
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "src/indigo/*.cpp")
  add_library(IdService STATIC ${service_sources})
  target_include_directories(IdService PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(IdService PUBLIC IdCommon PRIVATE IdStdLib indigo_runtime_drivers)
  target_compile_features(IdService PUBLIC cxx_std_20)
  set_target_properties(IdService PROPERTIES POSITION_INDEPENDENT_CODE ON)

  add_subdirectory(rpc)
endif()
