option(INDIGO_BUILD_CSHARP_TESTS "Enable .NET 8 binding integration tests" OFF)
if(INDIGO_BUILD_CSHARP_TESTS)
    find_program(INDIGO_DOTNET_EXECUTABLE dotnet REQUIRED)
    if(TARGET indigod)
        set(test_name Service.CSharpRpc)
        set(server_option "-DSERVER=$<TARGET_FILE:indigod>")
    else()
        set(test_name Service.CSharpBinding)
        set(server_option)
    endif()

    add_test(NAME ${test_name} COMMAND "${CMAKE_COMMAND}"
        "-DCOMPILER=$<TARGET_FILE:idcompiler>" "-DBINDER=$<TARGET_FILE:IndigoBind>"
        ${server_option}
        "-DDOTNET=${INDIGO_DOTNET_EXECUTABLE}"
        "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/csharp-integration"
        -P "${INDIGO_TEST_CMAKE_DIR}/service/csharp/integration.cmake")
    set_tests_properties(${test_name} PROPERTIES TIMEOUT 120)
endif()
