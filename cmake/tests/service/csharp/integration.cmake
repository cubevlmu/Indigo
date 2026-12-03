set(test_source_dir "${CMAKE_CURRENT_LIST_DIR}/../../../../tests/service/csharp")

file(MAKE_DIRECTORY "${WORK_DIR}")
set(fixtures "${test_source_dir}/../fixtures")

function(run_checked)
    execute_process(COMMAND ${ARGV} RESULT_VARIABLE result)
    if(NOT result STREQUAL "0")
        message(FATAL_ERROR "Command failed: ${ARGV} (${result})")
    endif()
endfunction()

set(artifact "${WORK_DIR}/binding.indi")
set(generated "${WORK_DIR}/Binding.g.cs")
run_checked("${COMPILER}" compile "${fixtures}/binding.ind" -o "${artifact}")
run_checked("${BINDER}" --input "${artifact}" --output "${generated}")
run_checked("${BINDER}" --input "${artifact}" --output "${WORK_DIR}/Repeat.g.cs")
run_checked("${CMAKE_COMMAND}" -E compare_files "${generated}" "${WORK_DIR}/Repeat.g.cs")
run_checked("${BINDER}" --input "${artifact}" --output "${WORK_DIR}/contract.json" --format contract-json)
run_checked("${BINDER}" --input "${artifact}" --output "${WORK_DIR}/repeat-contract.json" --format contract-json)
run_checked("${CMAKE_COMMAND}" -E compare_files "${WORK_DIR}/contract.json" "${WORK_DIR}/repeat-contract.json")
file(READ "${WORK_DIR}/contract.json" contract)
string(JSON version GET "${contract}" contractVersion)
string(JSON function GET "${contract}" functions 0 function)
string(JSON parameter GET "${contract}" functions 0 contract parameters 0 0)
string(JSON scalar GET "${contract}" functions 0 contract parameters 0 1 0)
if(NOT version EQUAL 2 OR NOT function STREQUAL "Accounts.Add" OR NOT parameter STREQUAL "id" OR NOT scalar EQUAL 3)
    message(FATAL_ERROR "Unexpected generated contract")
endif()
file(READ "${artifact}" header LIMIT 6 HEX)
if(NOT header STREQUAL "494e44490102")
    message(FATAL_ERROR "Aggregate fixture did not use INDI 1.2")
endif()
run_checked("${COMPILER}" verify "${artifact}")
set(scalar_artifact "${WORK_DIR}/scalar.indi")
run_checked("${COMPILER}" compile "${fixtures}/other.ind" -o "${scalar_artifact}")
run_checked("${COMPILER}" verify "${scalar_artifact}")
file(READ "${scalar_artifact}" scalar_header LIMIT 6 HEX)
if(NOT scalar_header STREQUAL "494e44490101")
    message(FATAL_ERROR "Scalar fixture did not retain INDI 1.1")
endif()
run_checked("${BINDER}" --input "${scalar_artifact}" --output "${WORK_DIR}/scalar-contract.json" --format contract-json)
file(READ "${WORK_DIR}/scalar-contract.json" scalar_contract)
string(JSON scalar_version GET "${scalar_contract}" contractVersion)
if(NOT scalar_version EQUAL 1)
    message(FATAL_ERROR "Scalar exports must retain Contract v1")
endif()
file(READ "${generated}" binding)
if(binding MATCHES "InternalAsync|object|dynamic")
    message(FATAL_ERROR "Emitted a private function or an untyped business API")
endif()

function(expect_diagnostic artifact expected)
    file(SHA256 "${generated}" original)
    execute_process(COMMAND "${BINDER}" --input "${artifact}" --output "${generated}"
        RESULT_VARIABLE result ERROR_VARIABLE diagnostic)
    file(SHA256 "${generated}" after)
    if(result STREQUAL "0" OR NOT diagnostic MATCHES "${expected}" OR NOT original STREQUAL after)
        message(FATAL_ERROR "Expected diagnostic '${expected}' without modifying bindings: ${diagnostic}")
    endif()
endfunction()

file(WRITE "${WORK_DIR}/legacy.ind" "func PrivateOnly() {}
")
run_checked("${COMPILER}" compile "${WORK_DIR}/legacy.ind" -o "${WORK_DIR}/legacy.indi")
expect_diagnostic("${WORK_DIR}/legacy.indi" "no public exports")
file(WRITE "${WORK_DIR}/invalid.indi" "invalid")
expect_diagnostic("${WORK_DIR}/invalid.indi" "invalid .indi")

file(WRITE "${WORK_DIR}/conflict.ind" [=[module Conflict
import "nested.ind"
@export
func Ping() {
}
]=])
file(WRITE "${WORK_DIR}/nested.ind" [=[module Conflict.Client.Inner
@export
func Pong() {
}
]=])
run_checked("${COMPILER}" compile "${WORK_DIR}/conflict.ind" -o "${WORK_DIR}/conflict.indi")
expect_diagnostic("${WORK_DIR}/conflict.indi" "namespace conflicts")

run_checked("${DOTNET}" build "${test_source_dir}/Indigo.BindingTests.csproj"
    --nologo --artifacts-path "${WORK_DIR}/dotnet" --output "${WORK_DIR}/app"
    "-p:GeneratedBinding=${generated}")
run_checked("${DOTNET}" "${WORK_DIR}/app/Indigo.BindingTests.dll")
if(DEFINED SERVER)
    run_checked("${DOTNET}" "${WORK_DIR}/app/Indigo.BindingTests.dll" "${artifact}" "${SERVER}")
endif()
