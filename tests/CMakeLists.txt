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

# Add tests to CTest
add_test(NAME ConfigTest COMMAND test_config)

# Enable Google Test discovery
include(GoogleTest)
gtest_discover_tests(test_config)

