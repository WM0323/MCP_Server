add_executable(config_demo 
    config_demo.cpp
)

add_executable(mcp_server_demo 
    mcp_server_demo.cpp
)

target_link_libraries(config_demo PRIVATE 
    mcp_lib
)

target_link_libraries(mcp_server_demo PRIVATE 
    mcp_lib
)