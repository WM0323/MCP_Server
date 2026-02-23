#pragma once

#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/fmt/ostr.h>
#include <memory>
#include <string>

namespace mcp {
namespace logger {


class Logger {
public:
    static Logger& getInstance();

    void init(const std::string& logger_name = "mcp",
              const std::string& log_file_path = "",
              size_t max_file_size = 10 * 1024 * 1024,  // 10MB
              size_t max_files = 5,
              bool console_output = true);
    
    void setLevel(spdlog::level::level_enum level);

    std::shared_ptr<spdlog::logger> getLogger();

    void flush();

    void shutdown();

private:
    Logger() = default;
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
    //引用计数线程安全
    std::shared_ptr<spdlog::logger> m_logger_;
    bool m_initialized_ = false;
};

}//logger

// 便捷宏：获取 Logger 单例引用
#define MCP_LOGGER (logger::Logger::getInstance())

/**
 * 初始化日志系统的宏
 * 使用示例: MCP_LOG_INIT("my_app", "logs/app.log");
 */
#define MCP_LOG_INIT(name, ...) \
    MCP_LOGGER.init(name, ##__VA_ARGS__)

/**
 * 设置日志级别的宏
 * 使用示例: MCP_LOG_SET_LEVEL(spdlog::level::debug);
 */
#define MCP_LOG_SET_LEVEL(level) \
    MCP_LOGGER.setLevel(level)

/**
 * 刷新日志缓冲区的宏
 */
#define MCP_LOG_FLUSH() \
    MCP_LOGGER.flush()

/**
 * 关闭日志系统的宏
 */
#define MCP_LOG_SHUTDOWN() \
    MCP_LOGGER.shutdown()

// ================================
// 日志记录宏定义
// ================================

/**
 * TRACE 级别日志宏
 * 使用示例: MCP_LOG_TRACE("这是一条trace日志: {}", value);
 */
#define MCP_LOG_TRACE(fmt, ...) \
    do { \
        auto logger = MCP_LOGGER.getLogger(); \
        if (logger) { \
            logger->trace("[{}:{}] " fmt, __FILE__, __LINE__, ##__VA_ARGS__); \
        } \
    } while (0)

/**
 * DEBUG 级别日志宏
 * 使用示例: MCP_LOG_DEBUG("调试信息: {}", debug_value);
 */
#define MCP_LOG_DEBUG(fmt, ...) \
    do { \
        auto logger = MCP_LOGGER.getLogger(); \
        if (logger) { \
            logger->debug("[{}:{}] " fmt, __FILE__, __LINE__, ##__VA_ARGS__); \
        } \
    } while (0)

/**
 * INFO 级别日志宏
 * 使用示例: MCP_LOG_INFO("程序启动成功");
 */
#define MCP_LOG_INFO(fmt, ...) \
    do { \
        auto logger = MCP_LOGGER.getLogger(); \
        if (logger) { \
            logger->info("[{}:{}] " fmt, __FILE__, __LINE__, ##__VA_ARGS__); \
        } \
    } while (0)

/**
 * WARN 级别日志宏
 * 使用示例: MCP_LOG_WARN("警告: 配置文件不存在，使用默认配置");
 */
#define MCP_LOG_WARN(fmt, ...) \
    do { \
        auto logger = MCP_LOGGER.getLogger(); \
        if (logger) { \
            logger->warn("[{}:{}] " fmt, __FILE__, __LINE__, ##__VA_ARGS__); \
        } \
    } while (0)

/**
 * ERROR 级别日志宏
 * 使用示例: MCP_LOG_ERROR("错误: 无法连接到服务器 {}", server_addr);
 */
#define MCP_LOG_ERROR(fmt, ...) \
    do { \
        auto logger = MCP_LOGGER.getLogger(); \
        if (logger) { \
            logger->error("[{}:{}] " fmt, __FILE__, __LINE__, ##__VA_ARGS__); \
        } \
    } while (0)

/**
 * CRITICAL 级别日志宏
 * 使用示例: MCP_LOG_CRITICAL("严重错误: 系统即将崩溃");
 */
#define MCP_LOG_CRITICAL(fmt, ...) \
    do { \
        auto logger = MCP_LOGGER.getLogger(); \
        if (logger) { \
            logger->critical("[{}:{}] " fmt, __FILE__, __LINE__, ##__VA_ARGS__);  \
        } \
    } while (0)

// ================================
// 性能测试宏 (可选)
// ================================

/**
 * 函数执行时间测量宏
 * 使用示例: 在函数开始处添加 MCP_LOG_FUNC_TIMER();
 */
#define MCP_LOG_FUNC_TIMER() \
    struct FuncTimer { \
        std::chrono::steady_clock::time_point start; \
        const char* func_name; \
        FuncTimer(const char* name) : start(std::chrono::steady_clock::now()), func_name(name) {} \
        ~FuncTimer() { \
            auto end = std::chrono::steady_clock::now(); \
            auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start); \
            MCP_LOG_DEBUG("函数 {} 执行时间: {}μs", func_name, duration.count()); \
        } \
    } _func_timer(__FUNCTION__)

// ================================
// 条件日志宏
// ================================

/**
 * 条件DEBUG日志宏
 * 使用示例: MCP_LOG_DEBUG_IF(condition, "只有满足条件才记录: {}", value);
 */
#define MCP_LOG_DEBUG_IF(condition, ...) \
    do { \
        if (condition) { \
            auto logger = MCP_LOGGER.getLogger(); \
            if (logger) { \
                logger->debug(__VA_ARGS__); \
            } \
        } \
    } while(0)

/**
 * 条件ERROR日志宏
 * 使用示例: MCP_LOG_ERROR_IF(error_code != 0, "操作失败，错误码: {}", error_code);
 */
#define MCP_LOG_ERROR_IF(condition, ...) \
    do { \
        if (condition) { \
            auto logger = MCP_LOGGER.getLogger(); \
            if (logger) { \
                logger->error(__VA_ARGS__); \
            } \
        } \
    } while(0)
}



