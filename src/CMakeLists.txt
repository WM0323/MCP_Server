# MCP Library
add_library(mcp_lib STATIC
    config/config.cpp
    logger/logger.cpp
    json_rpc/stdio_jsonrpc.cpp
    json_rpc/jsonrpc_serialization.cpp
    json_rpc/http_jsonrpc.cpp
    mcp/types.cpp
    mcp/mcp_server.cpp
)

# 设置 include 路径
target_include_directories(mcp_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/config
    ${CMAKE_CURRENT_SOURCE_DIR}/logger
    ${CMAKE_CURRENT_SOURCE_DIR}/json_rpc
    ${CMAKE_CURRENT_SOURCE_DIR}/mcp
)

target_link_libraries(mcp_lib
    Threads::Threads
)

# Link JSON library (using vcpkg)
target_link_libraries(mcp_lib nlohmann_json::nlohmann_json)

# Link spdlog library (using vcpkg)
target_link_libraries(mcp_lib spdlog::spdlog)

# Link cpp-httplib library (using vcpkg)
target_link_libraries(mcp_lib httplib::httplib)

# ===================================================================
# MCP Server - 统一服务器（支持 HTTP/stdio/both 三种模式）
# ===================================================================
add_executable(mcp_server
    mcp_server_main.cpp
)

target_link_libraries(mcp_server
    mcp_lib
)