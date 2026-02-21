#include <gtest/gtest.h>

#include "logger.h"

#include <filesystem>
#include <fstream>
#include <string>

using mcp::logger::Logger;

class LoggerTest : public ::testing::Test {
protected:
  static void SetUpTestSuite() {
    // 统一初始化一次：因为 logger.cpp 使用 call_once，进程内只能 init 一次
    test_log_dir_ = "../../logs/test";
    test_log_file_ = test_log_dir_ + "/test_logger.log";

    if (std::filesystem::exists(test_log_dir_)) {
      std::filesystem::remove_all(test_log_dir_);
    }
    std::filesystem::create_directories(test_log_dir_);

    // 初始化为“文件输出”（不输出控制台），便于所有测试读取同一文件
    // 只 init 一次，后续所有测试都复用这一个 logger
    Logger::getInstance().init("test_logger", test_log_file_, 1024 * 1024, 2, false);

    // 设为 trace，保证所有级别都能写入（各 test 再按需 setLevel）
    Logger::getInstance().setLevel(spdlog::level::trace);

    // 清空文件
    TruncateLogFile();
  }

  static void TearDownTestSuite() {
    Logger::getInstance().shutdown();
    if (std::filesystem::exists(test_log_dir_)) {
      std::filesystem::remove_all(test_log_dir_);
    }
  }

  void SetUp() override {
    // 每个测试开始前清空日志文件，避免相互影响
    TruncateLogFile();
  }

  static void TruncateLogFile() {
    std::filesystem::create_directories(test_log_dir_);
    std::ofstream ofs(test_log_file_, std::ios::out | std::ios::trunc);
    ofs.close();
  }

  static std::string ReadAll() {
    std::ifstream ifs(test_log_file_);
    std::string content((std::istreambuf_iterator<char>(ifs)),
                        std::istreambuf_iterator<char>());
    return content;
  }

  static std::string test_log_dir_;
  static std::string test_log_file_;
};

std::string LoggerTest::test_log_dir_;
std::string LoggerTest::test_log_file_;

// 测试 Logger 初始化（在 SetUpTestSuite 已完成，这里验证状态）
TEST_F(LoggerTest, InitializationTest) {
  auto logger = Logger::getInstance().getLogger();
  ASSERT_NE(logger, nullptr);
  EXPECT_EQ(logger->name(), "test_logger");
  EXPECT_TRUE(std::filesystem::exists(test_log_file_));
}

// 测试文件日志输出
TEST_F(LoggerTest, FileOutputTest) {
  auto logger = Logger::getInstance().getLogger();
  ASSERT_NE(logger, nullptr);

  logger->info("Test info message");
  logger->warn("Test warning message");
  logger->error("Test error message");

  Logger::getInstance().flush();

  EXPECT_TRUE(std::filesystem::exists(test_log_file_));
  std::string content = ReadAll();

  EXPECT_NE(content.find("Test info message"), std::string::npos);
  EXPECT_NE(content.find("Test warning message"), std::string::npos);
  EXPECT_NE(content.find("Test error message"), std::string::npos);
}

// 测试日志级别设置
TEST_F(LoggerTest, LogLevelTest) {
  Logger::getInstance().setLevel(spdlog::level::warn);

  auto logger = Logger::getInstance().getLogger();
  ASSERT_NE(logger, nullptr);

  logger->debug("Debug message - should not appear");
  logger->info("Info message - should not appear");
  logger->warn("Warn message - should appear");
  logger->error("Error message - should appear");

  Logger::getInstance().flush();

  std::string content = ReadAll();

  EXPECT_EQ(content.find("Debug message"), std::string::npos);
  EXPECT_EQ(content.find("Info message"), std::string::npos);
  EXPECT_NE(content.find("Warn message - should appear"), std::string::npos);
  EXPECT_NE(content.find("Error message - should appear"), std::string::npos);

  // 还原为 trace，避免影响后续测试
  Logger::getInstance().setLevel(spdlog::level::trace);
}

// 测试日志宏
TEST_F(LoggerTest, LogMacrosTest) {
  // 不要再 init（call_once 只允许一次），这里只要设置 level
  MCP_LOG_SET_LEVEL(spdlog::level::trace);

  MCP_LOG_TRACE("Trace log with value: {}", 42);
  MCP_LOG_DEBUG("Debug log with string: {}", "test");
  MCP_LOG_INFO("Info log");
  MCP_LOG_WARN("Warning log");
  MCP_LOG_ERROR("Error log");
  MCP_LOG_CRITICAL("Critical log");

  MCP_LOG_FLUSH();

  std::string content = ReadAll();

  // 你的宏会加 [file:line]，所以应包含本文件名
  EXPECT_NE(content.find("test_logger.cpp"), std::string::npos);

  EXPECT_NE(content.find("Info log"), std::string::npos);
  EXPECT_NE(content.find("Warning log"), std::string::npos);
  EXPECT_NE(content.find("Error log"), std::string::npos);
  EXPECT_NE(content.find("Critical log"), std::string::npos);
}

// 测试带位置信息的日志宏（现在所有宏都带位置信息）
TEST_F(LoggerTest, LogMacrosWithLocationTest) {
  MCP_LOG_SET_LEVEL(spdlog::level::debug);

  MCP_LOG_DEBUG("Debug message with location");
  MCP_LOG_ERROR("Error message with location");

  MCP_LOG_FLUSH();

  std::string content = ReadAll();

  EXPECT_NE(content.find("test_logger.cpp"), std::string::npos);
  EXPECT_NE(content.find("Debug message with location"), std::string::npos);
  EXPECT_NE(content.find("Error message with location"), std::string::npos);

  // 还原
  MCP_LOG_SET_LEVEL(spdlog::level::trace);
}

// 测试条件日志宏
TEST_F(LoggerTest, ConditionalLogMacrosTest) {
  MCP_LOG_SET_LEVEL(spdlog::level::debug);

  int value = 10;
  MCP_LOG_DEBUG_IF(value > 5, "Value is greater than 5: {}", value);
  MCP_LOG_DEBUG_IF(value < 5, "Value is less than 5: {}", value);

  int error_code = 0;
  MCP_LOG_ERROR_IF(error_code != 0, "Error occurred with code: {}", error_code);

  error_code = 404;
  MCP_LOG_ERROR_IF(error_code != 0, "Error occurred with code: {}", error_code);

  MCP_LOG_FLUSH();

  std::string content = ReadAll();

  EXPECT_NE(content.find("Value is greater than 5: 10"), std::string::npos);
  EXPECT_EQ(content.find("Value is less than 5"), std::string::npos);
  EXPECT_NE(content.find("Error occurred with code: 404"), std::string::npos);

  MCP_LOG_SET_LEVEL(spdlog::level::trace);
}

// 测试“未初始化”行为：严格契约版 logger 不会 auto-init
// 这里验证：未 init 时 getLogger 为 nullptr，且宏不会崩溃（只会静默/提示一次）
TEST(LoggerNoInitTest, NoAutoInitializationContract) {
  // 注意：这个测试必须在 LoggerTest suite 之前运行才成立。
  // 为了避免顺序依赖，这里只验证“宏调用不崩溃”。
  // 真正的 nullptr 验证请放在独立进程或禁用 SetUpTestSuite 的情况下。
  MCP_LOG_INFO("This should not crash even if logger is not initialized");
  SUCCEED();
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
