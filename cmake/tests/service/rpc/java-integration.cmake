set(test_source_dir "${CMAKE_CURRENT_LIST_DIR}/../../../../tests/service/rpc")

file(MAKE_DIRECTORY "${WORK_DIR}/classes")
set(artifact "${WORK_DIR}/rpc.indi")
set(contract "${WORK_DIR}/contract.json")
set(sdk "${test_source_dir}/../../../sdk/java/src")
execute_process(COMMAND "${COMPILER}" compile "${test_source_dir}/../fixtures/rpc.ind" -o "${artifact}"
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${BINDER}" --input "${artifact}" --output "${contract}" --format contract-json
    COMMAND_ERROR_IS_FATAL ANY)
set(generated "${WORK_DIR}/IndigoBindings.java")
execute_process(COMMAND "${BINDER}" --input "${artifact}" --output "${generated}" --format java
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${JAVAC}" -encoding UTF-8 --release 17 -cp "${GSON}" -d "${WORK_DIR}/classes"
    "${sdk}/main/java/indigo/RpcClient.java" "${test_source_dir}/java/RpcIntegration.java" "${generated}"
    COMMAND_ERROR_IS_FATAL ANY)
cmake_path(CONVERT "${WORK_DIR}/classes;${GSON}" TO_NATIVE_PATH_LIST classpath)
execute_process(COMMAND "${JAVA}" -cp "${classpath}" indigo.RpcIntegration "${SERVER}" "${artifact}"
    "${test_source_dir}/contract-v1-vectors.json" "${contract}" COMMAND_ERROR_IS_FATAL ANY)
