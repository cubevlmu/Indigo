if(NOT "$ENV{VCPKG_ROOT}" STREQUAL "")
  set(_indigo_vcpkg_root "$ENV{VCPKG_ROOT}")
elseif(NOT "$ENV{HOME}" STREQUAL "")
  set(_indigo_vcpkg_root "$ENV{HOME}/.local/share/vcpkg")
endif()

set(_indigo_vcpkg_toolchain "${_indigo_vcpkg_root}/scripts/buildsystems/vcpkg.cmake")
if(NOT EXISTS "${_indigo_vcpkg_toolchain}")
  message(FATAL_ERROR
    "vcpkg toolchain not found at '${_indigo_vcpkg_toolchain}'. "
    "Set VCPKG_ROOT to the vcpkg installation directory before starting CMake or VS Code.")
endif()

include("${_indigo_vcpkg_toolchain}")
unset(_indigo_vcpkg_toolchain)
unset(_indigo_vcpkg_root)
