# Google Test framework

# Config test
add_executable(test_config 
    test_config.cpp
)
target_link_libraries(test_config PRIVATE 
    mcp_lib 
    GTest::gtest 
    GTest::gtest_main
)

# Logger test
add_executable(test_logger
    test_logger.cpp
)
target_link_libraries(test_logger PRIVATE 
    mcp_lib 
    GTest::gtest 
)

# Add tests to CTest
add_test(NAME ConfigTest COMMAND test_config)
add_test(NAME LoggerTest COMMAND test_logger)

# Enable Google Test discovery
include(GoogleTest)
gtest_discover_tests(test_config)
gtest_discover_tests(test_logger)

