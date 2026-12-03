find_package(Java COMPONENTS Runtime REQUIRED)
find_package(CLI11 CONFIG REQUIRED)

set(INDIGO_ANTLR_VERSION "4.13.2")
find_package(antlr4-runtime ${INDIGO_ANTLR_VERSION} EXACT CONFIG REQUIRED)
if(TARGET antlr4_static)
    set(INDIGO_ANTLR_TARGET antlr4_static)
else()
    set(INDIGO_ANTLR_TARGET antlr4_shared)
endif()

set(INDIGO_ANTLR_JAR "" CACHE FILEPATH "Path to an existing ANTLR complete generator JAR")
if(NOT INDIGO_ANTLR_JAR)
    set(INDIGO_ANTLR_JAR "${CMAKE_CURRENT_BINARY_DIR}/antlr-${INDIGO_ANTLR_VERSION}-complete.jar")
    file(DOWNLOAD "https://www.antlr.org/download/antlr-${INDIGO_ANTLR_VERSION}-complete.jar"
        "${INDIGO_ANTLR_JAR}"
        EXPECTED_HASH SHA256=eae2dfa119a64327444672aff63e9ec35a20180dc5b8090b7a6ab85125df4d76
        TLS_VERIFY ON TIMEOUT 60 STATUS INDIGO_ANTLR_DOWNLOAD_STATUS)
    list(GET INDIGO_ANTLR_DOWNLOAD_STATUS 0 INDIGO_ANTLR_DOWNLOAD_CODE)
    if(NOT INDIGO_ANTLR_DOWNLOAD_CODE EQUAL 0)
        message(FATAL_ERROR "Could not download ANTLR: ${INDIGO_ANTLR_DOWNLOAD_STATUS}. Set INDIGO_ANTLR_JAR to a local jar.")
    endif()
elseif(NOT EXISTS "${INDIGO_ANTLR_JAR}")
    message(FATAL_ERROR
        "ANTLR generator JAR not found: ${INDIGO_ANTLR_JAR}. "
        "Set INDIGO_ANTLR_JAR to antlr-${INDIGO_ANTLR_VERSION}-complete.jar.")
endif()

set(INDIGO_ANTLR_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(INDIGO_ANTLR_LEXER "${CMAKE_CURRENT_SOURCE_DIR}/grammar/IndigoLexer.g4")
set(INDIGO_ANTLR_PARSER "${CMAKE_CURRENT_SOURCE_DIR}/grammar/IndigoParser.g4")
set(INDIGO_ANTLR_GENERATED
    "${INDIGO_ANTLR_GEN_DIR}/IndigoLexer.cpp"
    "${INDIGO_ANTLR_GEN_DIR}/IndigoLexer.h"
    "${INDIGO_ANTLR_GEN_DIR}/IndigoParser.cpp"
    "${INDIGO_ANTLR_GEN_DIR}/IndigoParser.h"
    "${INDIGO_ANTLR_GEN_DIR}/IndigoParserBaseVisitor.cpp"
    "${INDIGO_ANTLR_GEN_DIR}/IndigoParserBaseVisitor.h"
    "${INDIGO_ANTLR_GEN_DIR}/IndigoParserVisitor.cpp"
    "${INDIGO_ANTLR_GEN_DIR}/IndigoParserVisitor.h"
)

add_custom_command(
    OUTPUT ${INDIGO_ANTLR_GENERATED}
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${INDIGO_ANTLR_GEN_DIR}"
    COMMAND "${Java_JAVA_EXECUTABLE}" -jar "${INDIGO_ANTLR_JAR}"
        -Dlanguage=Cpp -visitor -no-listener -Xexact-output-dir
        -o "${INDIGO_ANTLR_GEN_DIR}" "${INDIGO_ANTLR_LEXER}"
    COMMAND "${Java_JAVA_EXECUTABLE}" -jar "${INDIGO_ANTLR_JAR}"
        -Dlanguage=Cpp -visitor -no-listener -Xexact-output-dir
        -lib "${INDIGO_ANTLR_GEN_DIR}"
        -o "${INDIGO_ANTLR_GEN_DIR}" "${INDIGO_ANTLR_PARSER}"
    DEPENDS "${INDIGO_ANTLR_LEXER}" "${INDIGO_ANTLR_PARSER}" "${INDIGO_ANTLR_JAR}"
    COMMENT "Generating Indigo ANTLR4 C++ lexer/parser"
    VERBATIM
)

file(GLOB_RECURSE compiler_sources CONFIGURE_DEPENDS "src/indigo/*.cpp")
add_library(IdCompiler STATIC ${compiler_sources} ${INDIGO_ANTLR_GENERATED})
target_include_directories(IdCompiler PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
  "${INDIGO_ANTLR_GEN_DIR}"
)
target_link_libraries(IdCompiler PUBLIC IdCommon ${INDIGO_ANTLR_TARGET})

file(GLOB cli_sources CONFIGURE_DEPENDS "src/*.cpp")
add_executable(idcompiler ${cli_sources})
target_link_libraries(idcompiler PRIVATE indigo_version IdCompiler CLI11::CLI11)
