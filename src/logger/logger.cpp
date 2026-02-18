#include "logger.h"

#include <filesystem>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace mcp {
namespace logger {

namespace {//只在logger.cpp 文件内部可见

// 控制台：开发调试，级别带颜色
//2025-06-20 15:30:10.123 [INFO] [mcp] server started
constexpr const char* kConsolePattern =
    "%Y-%m-%d %H:%M:%S.%e [%^%l%$] [%n] %v";

// 文件：线上排查，无颜色 + 线程 id
// 带颜色会乱码
//[%l] = [info], [%n]= [mcp], %v = 日志正文
// 2025-06-20 15:30:10.123 [INFO] [mcp] [tid 12345] server started
constexpr const char* kFilePattern =
    "%Y-%m-%d %H:%M:%S.%e [%l] [%n] [tid %t] %v";

constexpr spdlog::level::level_enum kDefaultLevel = spdlog::level::info;

std::once_flag g_init_once;
std::mutex g_mu;

// 用于“未初始化提示只输出一次”
std::once_flag g_warn_uninitialized_once;

bool EnsureParentDirExistsOrThrow(const std::string& file_path) {
  if (file_path.empty()) return true;

  std::filesystem::path p(file_path);
  std::filesystem::path parent = p.parent_path();
  if (parent.empty()) return true;

  std::error_code ec;
  std::filesystem::create_directories(parent, ec);
  if (ec) {
    throw std::runtime_error(
        "Failed to create log directory: " + parent.string() +
        " (ec=" + std::to_string(ec.value()) + ")");
  }
  return true;
}

void WarnUninitializedOnce() {
  std::call_once(g_warn_uninitialized_once, []() {
    std::cerr
        << "[mcp::logger] Logger is not initialized. Call MCP_LOG_INIT(...) "
           "early (e.g., in main()). Logs will be dropped until then.\n";
  });
}

}  // namespace

Logger& Logger::getInstance() {
  static Logger instance;  // Meyers Singleton
  return instance;
}

Logger::~Logger() { shutdown(); }

void Logger::init(const std::string& logger_name,
                  const std::string& log_file_path,
                  size_t max_file_size,
                  size_t max_files,
                  bool console_output) {
  std::call_once(g_init_once, [&]() {
    std::lock_guard<std::mutex> lk(g_mu);

    // 1) 决定 sink 开关：至少保证有一个 sink，不然就是“黑洞日志”
    bool enable_console = console_output;
    bool enable_file = !log_file_path.empty();

    if (!enable_console && !enable_file) {
      // 既不要 console、也不给 file path —— 这属于配置错误，fail fast
      throw std::invalid_argument(
          "Logger init invalid: both console_output=false and log_file_path empty.");
    }

    std::vector<spdlog::sink_ptr> sinks;
    sinks.reserve(2);

    // 2) console sink
    if (enable_console) {
      auto console_sink =
          std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
      console_sink->set_level(spdlog::level::trace);
      console_sink->set_pattern(kConsolePattern);
      sinks.push_back(std::move(console_sink));
    }

    // 3) file sink（目录创建失败：如果有 console 则降级；否则抛异常）
    if (enable_file) {
      try {
        EnsureParentDirExistsOrThrow(log_file_path);

        auto file_sink =
            std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
                log_file_path, max_file_size, max_files,
                false /*truncate: keep history*/);
        file_sink->set_level(spdlog::level::trace);
        file_sink->set_pattern(kFilePattern);
        sinks.push_back(std::move(file_sink));
      } catch (const std::exception& e) {
        if (!enable_console) {
          throw;  // 没有 console 兜底，直接失败
        }
        // 有 console 就降级：只保留 console sink
        spdlog::warn(
            "File sink disabled due to init error: {}. Falling back to console.",
            e.what());
      }
    }

    if (sinks.empty()) {
      // 理论上不会发生，但留个保险
      throw std::runtime_error("Logger init failed: no sinks created.");
    }

    // 4) 创建 logger（多 sink）
    m_logger_ = std::make_shared<spdlog::logger>(
        logger_name, sinks.begin(), sinks.end());

    // 默认级别 + flush 策略（性能合理：err 以上自动 flush）
    m_logger_->set_level(kDefaultLevel);
    m_logger_->flush_on(spdlog::level::err);

    // 5) 注册到 spdlog registry + 设置 default logger
    // 先 drop 同名，避免重复注册冲突
    spdlog::drop(logger_name);
    spdlog::register_logger(m_logger_);
    spdlog::set_default_logger(m_logger_);

    m_initialized_ = true;

    // 6) 启动提示（只在 init 成功时写一次）
    m_logger_->info("Logger initialized - name: {}, file: {}, console: {}",
                   logger_name,
                   log_file_path.empty() ? "disabled" : log_file_path,
                   console_output ? "enabled" : "disabled");
  });
}

void Logger::setLevel(spdlog::level::level_enum level) {
  std::lock_guard<std::mutex> lk(g_mu);
  if (!m_logger_) {
    WarnUninitializedOnce();
    return;
  }
  m_logger_->set_level(level);
  spdlog::set_level(level);  // 同步全局接口一致性
  m_logger_->info("Logger level set to: {}", spdlog::level::to_string_view(level));
}

std::shared_ptr<spdlog::logger> Logger::getLogger() {
  std::lock_guard<std::mutex> lk(g_mu);
  if (!m_logger_) {
    WarnUninitializedOnce();
    return nullptr;
  }
  return m_logger_;
}

void Logger::flush() {
  std::lock_guard<std::mutex> lk(g_mu);
  if (!m_logger_) {
    return;
  }
  m_logger_->flush();
}

void Logger::shutdown() {
  std::lock_guard<std::mutex> lk(g_mu);
  if (!m_initialized_) return;

  try {
    if (m_logger_) m_logger_->flush();
  } catch (...) {
    // 析构/退出阶段不抛异常
  }

  spdlog::shutdown();  // 清 registry + sinks
  m_logger_.reset();
  m_initialized_ = false;
}

}  // namespace logger
}  // namespace mcp
