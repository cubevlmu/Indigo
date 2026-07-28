file(GLOB ir_sources CONFIGURE_DEPENDS "*.cpp")
add_executable(indigo_ir_gtests ${ir_sources})
target_link_libraries(indigo_ir_gtests PRIVATE IdCompiler GTest::gtest_main)
gtest_discover_tests(indigo_ir_gtests)
