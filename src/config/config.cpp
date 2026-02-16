// config.cpp
#include "config.h"

#include <fstream>
#include <iostream>
#include <string>

namespace mcp {

//static 只在类内部声明时写一次。
Config& Config::GetInstance() {
  // Meyers' Singleton: C++11 起局部静态初始化线程安全
  static Config instance;
  return instance;
}

bool Config::LoadFromFile(const std::string& config_file_path) {
  loaded_ = false;
  config_file_path_ = config_file_path;
  config_data_.clear();

  std::ifstream config_file(config_file_path);
  if (!config_file.is_open()) {
    std::cerr << "Failed to open config file: " << config_file_path << '\n';
    return false;
  }

  try {
    config_file >> config_data_;
  } catch (const json::parse_error& e) {
    std::cerr << "Config parse error: " << e.what() << '\n';
    return false;
  } catch (const std::exception& e) {
    std::cerr << "Error reading config: " << e.what() << '\n';
    return false;
  }

  SetDefaults();

  if (!ValidateConfig()) {
    std::cerr << "Config validation failed\n";
    return false;
  }

  loaded_ = true;
  return true;
}//离开作用域，config_file自动关闭

bool Config::ValidateConfig() const {
  if (!config_data_.contains("server") || !config_data_["server"].is_object()) {
    std::cerr << "Missing required section: server\n";
    return false;
  }

  const json& server = config_data_["server"];
  if (!server.contains("port") || !server["port"].is_number_integer()) {
    std::cerr << "server.port must be an integer\n";
    return false;
  }

  const int port = server["port"].get<int>();
  if (port < 1 || port > 65535) {
    std::cerr << "Server port must be in range 1-65535: " << port << '\n';
    return false;
  }

  if (config_data_.contains("logging")) {
    const json& logging = config_data_["logging"];
    if (!logging.is_object()) {
      std::cerr << "logging must be an object\n";
      return false;
    }

    const std::string level =
        logging.value("log_level", std::string("info"));
    const bool ok_level =
        (level == "trace" || level == "debug" || level == "info" ||
         level == "warn" || level == "error" || level == "critical");
    if (!ok_level) {
      std::cerr << "Invalid log_level: " << level << '\n';
      return false;
    }

    const std::size_t file_size =
        logging.value("log_file_size", static_cast<std::size_t>(10 * 1024 * 1024));
    if (file_size == 0) {
      std::cerr << "log_file_size must be > 0\n";
      return false;
    }

    const int file_count = logging.value("log_file_count", 5);
    if (file_count <= 0) {
      std::cerr << "log_file_count must be > 0\n";
      return false;
    }
  }

  return true;
}

void Config::SetDefaults() {
  if (!config_data_.contains("server") || !config_data_["server"].is_object()) {
    config_data_["server"] = json::object();
  }

  json& server = config_data_["server"];
  if (!server.contains("port")) {
    server["port"] = 8080;  
  }

  if (!config_data_.contains("logging") || !config_data_["logging"].is_object()) {
    config_data_["logging"] = json::object();
  }

  json& logging = config_data_["logging"];
  if (!logging.contains("log_file_path")) {
    logging["log_file_path"] = "logs/server.log";
  }
  if (!logging.contains("log_level")) {
    logging["log_level"] = "info";
  }
  if (!logging.contains("log_file_size")) {
    logging["log_file_size"] = static_cast<std::size_t>(10 * 1024 * 1024);
  }
  if (!logging.contains("log_file_count")) {
    logging["log_file_count"] = 5;
  }
  if (!logging.contains("log_console_output")) {
    logging["log_console_output"] = true;
  }
}

int Config::GetServerPort() const {
  return config_data_["server"].value("port", 8080);
}

std::string Config::GetLogFilePath() const {
  return config_data_["logging"].value("log_file_path", std::string("logs/server.log"));
}

std::string Config::GetLogLevel() const {
  return config_data_["logging"].value("log_level", std::string("info"));
}

std::size_t Config::GetLogFileSize() const {
  return config_data_["logging"].value(
      "log_file_size", static_cast<std::size_t>(10 * 1024 * 1024));
}

int Config::GetLogFileCount() const {
  return config_data_["logging"].value("log_file_count", 5);
}

bool Config::GetLogConsoleOutput() const {
  return config_data_["logging"].value("log_console_output", true);
}

}  // namespace mcp
