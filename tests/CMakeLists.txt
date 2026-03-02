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


# MCP Server test
add_executable(test_mcp_server
    test_mcp_server.cpp
)
target_link_libraries(test_mcp_server
    mcp_lib
    GTest::gtest_main
)

# MCP integration test
add_executable(test_http_jsonrpc_intergation
    test_http_jsonrpc_intergation.cpp
)
target_link_libraries(test_http_jsonrpc_intergation
    mcp_lib
    GTest::gtest_main
)


# Add tests to CTest
add_test(NAME ConfigTest COMMAND test_config)
add_test(NAME LoggerTest COMMAND test_logger)
add_test(NAME JsonRpcTest COMMAND test_json_rpc)
add_test(NAME McpServerTest COMMAND test_mcp_server)
add_test(NAME HttpJsonRpcIntegrationTest COMMAND test_http_jsonrpc_intergation)

# Enable Google Test discovery
include(GoogleTest)
gtest_discover_tests(test_config)
gtest_discover_tests(test_logger)
gtest_discover_tests(test_json_rpc)
gtest_discover_tests(http_jsonrpc_test)
gtest_discover_tests(test_mcp_server)
gtest_discover_tests(test_http_jsonrpc_intergation)

