#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <memory>

namespace mcp {
    using json  = nlohmann::json;

class Config {
public:
    //局部静态变量
    static Config& GetInstance();

    bool LoadFromFile(const std::string& config_file_path);
    bool IsLoaded() const { return loaded_;}
    int GetServerPort() const;

    std::string GetLogFilePath() const;
    std::string GetLogLevel() const;
    size_t GetLogFileSize() const;
    int GetLogFileCount() const;
    bool GetLogConsoleOutput() const;

private:
    Config() = default;
    ~Config() = default;
    Config(const Config& other) = delete;
    Config& operator=(const Config& other) = delete;

    bool ValidateConfig() const;

    void SetDefaults();

    json config_data_;
    bool loaded_ = false;
    std::string config_file_path_;
};

#define MCP_CONFIG Config::GetInstance()

}
