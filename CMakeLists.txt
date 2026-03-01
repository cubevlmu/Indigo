cmake_minimum_required(VERSION 3.20)

option(INDIGO_BUILD_TESTS "Build Indigo GoogleTest suite" OFF)
option(INDIGO_BUILD_RPC "Build the loopback HTTP JSON-RPC host" OFF)
option(INDIGO_ENABLE_MYSQL "Build the MySQL execution driver" OFF)
option(INDIGO_ENABLE_POSTGRESQL "Build the PostgreSQL execution driver" OFF)

# The vcpkg toolchain installs manifest features during project().
if(INDIGO_BUILD_TESTS)
    list(APPEND VCPKG_MANIFEST_FEATURES tests)
endif()
if(INDIGO_BUILD_RPC)
    list(APPEND VCPKG_MANIFEST_FEATURES rpc)
endif()
if(INDIGO_ENABLE_MYSQL)
    list(APPEND VCPKG_MANIFEST_FEATURES mysql)
endif()
if(INDIGO_ENABLE_POSTGRESQL)
    list(APPEND VCPKG_MANIFEST_FEATURES postgresql)
endif()
list(REMOVE_DUPLICATES VCPKG_MANIFEST_FEATURES)

project(Indigo LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if(MSVC)
    add_compile_options(/Zc:preprocessor)
    add_compile_options(/utf-8)
endif()

if(INDIGO_BUILD_TESTS)
  enable_testing()
endif()

add_subdirectory(modules)
add_subdirectory(sdk/binding)

if(INDIGO_BUILD_TESTS)
  add_subdirectory(tests)
endif()
