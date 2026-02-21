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

# JSON RPC test
add_executable(test_json_rpc
    stdio_jsonrpc_test.cpp
)
target_link_libraries(test_json_rpc
    mcp_lib
    GTest::gtest_main
)

add_executable(http_jsonrpc_test
  http_jsonrpc_test.cpp
)

target_link_libraries(http_jsonrpc_test PRIVATE
  mcp_lib
  GTest::gtest_main
)



# Add tests to CTest
add_test(NAME ConfigTest COMMAND test_config)
add_test(NAME LoggerTest COMMAND test_logger)
add_test(NAME JsonRpcTest COMMAND test_json_rpc)

# Enable Google Test discovery
include(GoogleTest)
gtest_discover_tests(test_config)
gtest_discover_tests(test_logger)
gtest_discover_tests(test_json_rpc)
gtest_discover_tests(http_jsonrpc_test)

