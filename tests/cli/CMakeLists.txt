foreach(scenario FunctionRoundTrip Imports ProtectSource DatabaseRoundTrip RejectsInvalidSource RejectsInvalidBinary)
    add_test(NAME Cli.${scenario}
        COMMAND "${CMAKE_COMMAND}"
            "-DCOMPILER=$<TARGET_FILE:idcompiler>"
            "-DSCENARIO=${scenario}"
            "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/${scenario}"
            "-DFIXTURE_DIR=${CMAKE_SOURCE_DIR}/tests/compiler/fixtures"
            -P "${INDIGO_TEST_CMAKE_DIR}/cli/acceptance.cmake")
    set_tests_properties(Cli.${scenario} PROPERTIES TIMEOUT 60)
endforeach()

file(READ "${CMAKE_SOURCE_DIR}/vcpkg.json" manifest_json)
string(JSON expected_version GET "${manifest_json}" version)
string(REPLACE "." "[.]" version_pattern "${expected_version}")
foreach(tool idcompiler indigo indigod IndigoBind)
    if(TARGET ${tool})
        add_test(NAME Cli.Version.${tool} COMMAND ${tool} --version)
        set_tests_properties(Cli.Version.${tool} PROPERTIES
            PASS_REGULAR_EXPRESSION "^${tool} ${version_pattern}[\r\n]+$")
    endif()
endforeach()
