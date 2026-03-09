set(test_source_dir "${CMAKE_CURRENT_LIST_DIR}/../../../../tests/service/rpc")

file(MAKE_DIRECTORY "${WORK_DIR}")
set(artifact "${WORK_DIR}/rpc.indi")
set(contract "${WORK_DIR}/contract.json")
execute_process(COMMAND "${COMPILER}" compile "${test_source_dir}/../fixtures/rpc.ind" -o "${artifact}"
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${BINDER}" --input "${artifact}" --output "${contract}" --format contract-json
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" -E env
    "INDIGO_TEST_SERVER=${SERVER}" "INDIGO_TEST_ARTIFACT=${artifact}" "INDIGO_TEST_CONTRACT=${contract}"
    "${GO}" test -count=1 ./...
    WORKING_DIRECTORY "${test_source_dir}/go"
    COMMAND_ERROR_IS_FATAL ANY)
set(application "${WORK_DIR}/generated")
file(MAKE_DIRECTORY "${application}")
get_filename_component(sdk "${test_source_dir}/../../../sdk/go" ABSOLUTE)
file(WRITE "${application}/go.mod" "module indigo-generated-test\n\ngo 1.22\n\nrequire indigo/sdk/go v0.0.0\nreplace indigo/sdk/go => \"${sdk}\"\n")
execute_process(COMMAND "${BINDER}" --input "${artifact}" --output "${application}/bindings.go" --format go
    COMMAND_ERROR_IS_FATAL ANY)
configure_file("${test_source_dir}/generated_integration_test.go" "${application}/generated_integration_test.go" COPYONLY)
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "INDIGO_TEST_SERVER=${SERVER}" "INDIGO_TEST_ARTIFACT=${artifact}"
    "${GO}" test -count=1 ./... WORKING_DIRECTORY "${application}" COMMAND_ERROR_IS_FATAL ANY)
