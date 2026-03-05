cmake_minimum_required(VERSION 3.20)

file(MAKE_DIRECTORY "${WORK_DIR}")

function(run_cli output)
    execute_process(COMMAND "${COMPILER}" ${ARGN}
        WORKING_DIRECTORY "${WORK_DIR}"
        RESULT_VARIABLE status OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 15)
    if(NOT "${status}" STREQUAL "0")
        message(FATAL_ERROR "Compiler command failed (${status}): ${ARGN}\n${stdout}${stderr}")
    endif()
    set(${output} "${stdout}" PARENT_SCOPE)
endfunction()

function(assert_contains text expected)
    string(FIND "${text}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Expected '${expected}' in dump:\n${text}")
    endif()
endfunction()

function(expect_compile_failure name source expected)
    file(WRITE "${WORK_DIR}/${name}.ind" "${source}")
    # Only remove the known output of this case, so an earlier run cannot hide a write.
    file(REMOVE "${WORK_DIR}/${name}.indi")
    execute_process(COMMAND "${COMPILER}" compile "${name}.ind" -o "${name}.indi"
        WORKING_DIRECTORY "${WORK_DIR}"
        RESULT_VARIABLE status OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 15)
    if(NOT "${status}" STREQUAL "1")
        message(FATAL_ERROR "Invalid source ${name} did not fail normally (${status}): ${stdout}${stderr}")
    endif()
    assert_contains("${stderr}" "${expected}")
    if(EXISTS "${WORK_DIR}/${name}.indi")
        message(FATAL_ERROR "Invalid source ${name} produced a binary")
    endif()
endfunction()

if(SCENARIO STREQUAL "FunctionRoundTrip")
    foreach(mode release debug)
        set(flags)
        if(mode STREQUAL "debug")
            list(APPEND flags --debug)
        endif()
        run_cli(ignored compile "${FIXTURE_DIR}/valid/04_function.ind" -o "${mode}.indi" ${flags})
        run_cli(ignored verify "${mode}.indi")
        run_cli(dump dump "${mode}.indi")
        assert_contains("${dump}" "Add")
        assert_contains("${dump}" " = Add %")
        file(SIZE "${WORK_DIR}/${mode}.indi" ${mode}_size)
    endforeach()
    if(NOT debug_size GREATER release_size)
        message(FATAL_ERROR "--debug did not add source metadata")
    endif()
elseif(SCENARIO STREQUAL "Imports")
    file(MAKE_DIRECTORY "${WORK_DIR}/lib" "${WORK_DIR}/shared")
    file(WRITE "${WORK_DIR}/main.ind" [=[module App
import "lib/functions.ind"
import "lib/../lib/functions.ind"
func Entry() : int {
    return Increment(4)
}
]=])
    file(WRITE "${WORK_DIR}/lib/functions.ind" [=[module Helpers
import "../shared/base.ind"
func Increment(value : int) : int {
    return value + Base()
}
]=])
    file(WRITE "${WORK_DIR}/shared/base.ind" [=[module Constants
import "../main.ind"
func Base() : int {
    return 1
}
]=])
    run_cli(ignored compile main.ind -o imports.indi)
    run_cli(ignored verify imports.indi)
    run_cli(dump dump imports.indi)
    foreach(name Entry Increment Base)
        assert_contains("${dump}" "${name}")
    endforeach()
    assert_contains("${dump}" "Call #")
elseif(SCENARIO STREQUAL "ProtectSource")
    file(WRITE "${WORK_DIR}/main.ind" "module App
import \"lib.ind\"
func main() : int {
    return Number()
}
")
    file(WRITE "${WORK_DIR}/lib.ind" "module Library
func Number() : int {
    return 7
}
")
    foreach(output main.ind lib.ind)
        file(SHA256 "${WORK_DIR}/${output}" before)
        execute_process(COMMAND "${COMPILER}" compile main.ind -o "./${output}"
            WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE status ERROR_VARIABLE message)
        file(SHA256 "${WORK_DIR}/${output}" after)
        if(NOT status STREQUAL "1" OR NOT before STREQUAL after)
            message(FATAL_ERROR "Compiler did not protect ${output}")
        endif()
        assert_contains("${message}" "output would overwrite source file")
    endforeach()
elseif(SCENARIO STREQUAL "DatabaseRoundTrip")
    file(WRITE "${WORK_DIR}/database.ind" [=[database Main {
    table User {
        id : int64 primary auto
        age : int = 0
    }
}
func Adults(minAge : int) : User[] {
    return from User u
        where u.age >= minAge
        select u
}
func Mutate(id : int64, age : int) {
    transaction {
        insert new User { age: age }
        update User u
        where u.id == id
        set {
            u.age += 1
        }
        delete User u
        where u.id == id
    }
}
]=])
    run_cli(ignored compile database.ind -o database.indi --debug)
    run_cli(ignored verify database.indi)
    run_cli(dump dump database.indi)
    foreach(name User Adults Mutate)
        assert_contains("${dump}" "${name}")
    endforeach()
elseif(SCENARIO STREQUAL "RejectsInvalidSource")
    expect_compile_failure(syntax "func Bad( {\n" "syntax.ind:1:")
    expect_compile_failure(semantic "func Bad() : int {\n    return missing\n}\n" "error:")
    expect_compile_failure(missing_import "import \"missing.ind\"\n" "cannot read source file:")
    expect_compile_failure(empty_import "import \"\"\n" "import path is empty")
    expect_compile_failure(nul_import [=[import "bad\0.ind"
]=] "contains NUL")
    expect_compile_failure(self_import "module Self\nimport \"self_import.ind\"\n" "cannot import itself")
    # Frontend failures in a dependency retain that file's path and location.
    file(WRITE "${WORK_DIR}/bad_dependency.ind" "func Bad( {\n")
    expect_compile_failure(bad_import "import \"bad_dependency.ind\"\n" "bad_dependency.ind:1:")
    execute_process(COMMAND "${COMPILER}" compile no_source.ind -o absent.indi
        WORKING_DIRECTORY "${WORK_DIR}" RESULT_VARIABLE status ERROR_VARIABLE stderr TIMEOUT 15)
    if(NOT "${status}" STREQUAL "1")
        message(FATAL_ERROR "Missing source did not fail normally: ${status}")
    endif()
    assert_contains("${stderr}" "cannot read source file:")
elseif(SCENARIO STREQUAL "RejectsInvalidBinary")
    file(WRITE "${WORK_DIR}/broken.indi" "not an INDI binary")
    foreach(command verify dump)
        execute_process(COMMAND "${COMPILER}" ${command} broken.indi
            WORKING_DIRECTORY "${WORK_DIR}"
            RESULT_VARIABLE status OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr TIMEOUT 15)
        if(NOT "${status}" STREQUAL "1")
            message(FATAL_ERROR "${command} accepted malformed binary or crashed: ${status}")
        endif()
        assert_contains("${stderr}" "error at")
    endforeach()
else()
    message(FATAL_ERROR "Unknown CLI scenario: ${SCENARIO}")
endif()
