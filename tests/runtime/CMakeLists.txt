file(GLOB runtime_test_sources CONFIGURE_DEPENDS "*.cpp")
add_executable(indigo_runtime_gtests ${runtime_test_sources})
target_link_libraries(indigo_runtime_gtests PRIVATE indigo_runtime_sqlite GTest::gtest_main)
gtest_discover_tests(indigo_runtime_gtests TEST_PREFIX "Runtime." PROPERTIES TIMEOUT 60)

if(TARGET idcompiler)
  file(GLOB database_test_sources CONFIGURE_DEPENDS "database/*.cpp")
  add_executable(indigo_database_backends ${database_test_sources})
  target_link_libraries(indigo_database_backends PRIVATE indigo_runtime_drivers GTest::gtest_main)
  set(backends sqlite)
  if(INDIGO_ENABLE_MYSQL)
      list(APPEND backends mysql)
  endif()
  if(INDIGO_ENABLE_POSTGRESQL)
      list(APPEND backends postgresql)
  endif()
  foreach(backend IN LISTS backends)
      add_test(NAME Runtime.Database.${backend} COMMAND "${CMAKE_COMMAND}"
          "-DCOMPILER=$<TARGET_FILE:idcompiler>"
          "-DTEST_PROGRAM=$<TARGET_FILE:indigo_database_backends>"
          "-DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/database/database_backends.ind"
          "-DARTIFACT=${CMAKE_CURRENT_BINARY_DIR}/${backend}-backends.indi"
          "-DBACKEND=${backend}" -P "${INDIGO_TEST_CMAKE_DIR}/runtime/database_backends.cmake")
      set_tests_properties(Runtime.Database.${backend} PROPERTIES
          TIMEOUT 45 SKIP_REGULAR_EXPRESSION "missing dedicated backend settings")
  endforeach()

  file(GLOB stdlib_test_sources CONFIGURE_DEPENDS "standardlib/*.cpp")
  add_executable(indigo_runtime_stdlib_tests ${stdlib_test_sources})
  target_include_directories(indigo_runtime_stdlib_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(indigo_runtime_stdlib_tests PRIVATE IdStdLib GTest::gtest_main)

  foreach(mode Source Cli Direct)
      add_test(NAME Runtime.StandardLibrary.${mode}
          COMMAND "${CMAKE_COMMAND}"
              "-DCOMPILER=$<TARGET_FILE:idcompiler>"
              "-DRUNNER=$<TARGET_FILE:indigo>"
              "-DTEST_RUNNER=$<TARGET_FILE:indigo_runtime_stdlib_tests>"
              "-DREPO_ROOT=${CMAKE_CURRENT_SOURCE_DIR}/../.."
              "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/StandardLibrary${mode}"
              "-DMODE=${mode}"
              -P "${INDIGO_TEST_CMAKE_DIR}/runtime/stdlib_source.cmake")
      set_tests_properties(Runtime.StandardLibrary.${mode} PROPERTIES TIMEOUT 90)
  endforeach()
  foreach(scenario Persistence Transactions Arrays Queries)
      add_test(NAME Runtime.${scenario}
          COMMAND "${CMAKE_COMMAND}"
              "-DCOMPILER=$<TARGET_FILE:idcompiler>"
              "-DRUNNER=$<TARGET_FILE:indigo>"
              "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/${scenario}"
              "-DSCENARIO=${scenario}"
              -P "${INDIGO_TEST_CMAKE_DIR}/runtime/source_regressions.cmake")
      set_tests_properties(Runtime.${scenario} PROPERTIES TIMEOUT 90)
  endforeach()
endif()
