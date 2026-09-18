find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME Service.JsonRpc COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/integration.py"
    "$<TARGET_FILE:idcompiler>" "$<TARGET_FILE:indigod>"
    "${CMAKE_CURRENT_SOURCE_DIR}/../fixtures/rpc.ind"
    "${CMAKE_CURRENT_BINARY_DIR}/rpc-integration")
set_tests_properties(Service.JsonRpc PROPERTIES TIMEOUT 45)

option(INDIGO_BUILD_GO_TESTS "Enable Go Connector integration tests" OFF)
if(INDIGO_BUILD_GO_TESTS)
    find_program(INDIGO_GO_EXECUTABLE go REQUIRED)
    add_test(NAME Service.GoRpc COMMAND "${CMAKE_COMMAND}"
        "-DCOMPILER=$<TARGET_FILE:idcompiler>" "-DSERVER=$<TARGET_FILE:indigod>"
        "-DBINDER=$<TARGET_FILE:IndigoBind>"
        "-DGO=${INDIGO_GO_EXECUTABLE}"
        "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/go-integration"
        -P "${INDIGO_TEST_CMAKE_DIR}/service/rpc/go-integration.cmake")
    set_tests_properties(Service.GoRpc PROPERTIES TIMEOUT 120)
endif()

option(INDIGO_BUILD_JAVA_TESTS "Enable Java Connector integration tests" OFF)
if(INDIGO_BUILD_JAVA_TESTS)
    find_package(Java 17 REQUIRED COMPONENTS Runtime Development)
    set(INDIGO_GSON_JAR "" CACHE FILEPATH "Path to gson-2.15.0.jar for Java Connector tests")
    if(NOT EXISTS "${INDIGO_GSON_JAR}")
        message(FATAL_ERROR "Set INDIGO_GSON_JAR to the Gson JAR declared in sdk/java/pom.xml")
    endif()
    add_test(NAME Service.JavaRpc COMMAND "${CMAKE_COMMAND}"
        "-DCOMPILER=$<TARGET_FILE:idcompiler>" "-DSERVER=$<TARGET_FILE:indigod>"
        "-DBINDER=$<TARGET_FILE:IndigoBind>"
        "-DJAVA=${Java_JAVA_EXECUTABLE}" "-DJAVAC=${Java_JAVAC_EXECUTABLE}"
        "-DGSON=${INDIGO_GSON_JAR}" "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/java-integration"
        -P "${INDIGO_TEST_CMAKE_DIR}/service/rpc/java-integration.cmake")
    set_tests_properties(Service.JavaRpc PROPERTIES TIMEOUT 120)
endif()
