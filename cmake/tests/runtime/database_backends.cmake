execute_process(COMMAND "${COMPILER}" compile "${FIXTURE}" -o "${ARTIFACT}" RESULT_VARIABLE rc)
if(NOT rc STREQUAL "0")
    message(FATAL_ERROR "Backend fixture compilation failed: ${rc}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E env
    "INDIGO_TEST_BACKEND=${BACKEND}" "INDIGO_TEST_ARTIFACT=${ARTIFACT}" "${TEST_PROGRAM}" RESULT_VARIABLE rc)
if(NOT rc STREQUAL "0")
    message(FATAL_ERROR "Backend integration failed: ${rc}")
endif()
