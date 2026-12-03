set(INDIGO_TEST_CMAKE_DIR "${CMAKE_CURRENT_LIST_DIR}/../cmake/tests")

find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

add_subdirectory(runtime)
if(TARGET IdCompiler)
  add_subdirectory(compiler)
  add_subdirectory(ir)
  add_subdirectory(cli)
endif()
if(TARGET idcompiler)
  add_subdirectory(service)
endif()
