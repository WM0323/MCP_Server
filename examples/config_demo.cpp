#include "config.h"

#include <iostream>

using namespace mcp;

int main() {

    if (!MCP_CONFIG.LoadFromFile("../../config/server.json")) {
        std::cerr << "Load config failed\n";
        return 1;
    }

    std::cout << "port=" << MCP_CONFIG.GetServerPort() << "\n";
    std::cout << "log_level=" << MCP_CONFIG.GetLogLevel() << "\n";
    std::cout << "log_file_path=" << MCP_CONFIG.GetLogFilePath() << "\n";
    return 0;
}