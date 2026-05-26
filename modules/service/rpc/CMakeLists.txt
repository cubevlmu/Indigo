find_package(httplib CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(yaml-cpp CONFIG REQUIRED)

file(GLOB rpc_sources CONFIGURE_DEPENDS "*.cpp")
add_executable(indigod ${rpc_sources})
target_link_libraries(indigod PRIVATE indigo_version IdService httplib::httplib nlohmann_json::nlohmann_json yaml-cpp::yaml-cpp)
