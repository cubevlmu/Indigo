cmake_minimum_required(VERSION 3.20)
project(IndigoRuntimeStandalone LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

option(INDIGO_ENABLE_MYSQL "Build the MySQL execution driver" OFF)
option(INDIGO_ENABLE_POSTGRESQL "Build the PostgreSQL execution driver" OFF)
option(INDIGO_BUILD_TESTS "Build standalone Runtime GoogleTests" ON)

add_subdirectory(../../common common)
add_subdirectory(.. runtime)
add_subdirectory(../../standardlib standardlib)

if(INDIGO_BUILD_TESTS)
  enable_testing()
  add_subdirectory(../../../tests tests)
endif()
