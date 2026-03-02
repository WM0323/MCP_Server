// MCP 服务器核心类实现
#include "mcp_server.h"
#include "logger.h"

#include <stdexcept>
#include <utility>
#include <ctime>


namespace mcp {

namespace {

// 统一的 SSE 事件发送：
// - 锁内只拷贝 callback
// - 锁外执行 callback（避免 callback 内部再触发 server 调用造成死锁）
inline void emit_sse_event(const McpServer::SseEventCallback& cb_copy, const json& payload) {
    if (cb_copy) {
        cb_copy(payload);
    }
}

} // namespace

// 构造函数
McpServer::McpServer(const std::string& name, const std::string& version) {
    server_info_.name = name;
    server_info_.version = version;

    // 设置默认能力（保持你原有逻辑）
    {
        std::unique_lock<std::shared_mutex> cap_lock(capabilities_mutex_);
        capabilities_.tools = ServerCapabilities::ToolsCapability{false};
        capabilities_.resources = ServerCapabilities::ResourcesCapability{false, false};
        capabilities_.prompts = ServerCapabilities::PromptsCapability{false};
    }
}

InitializeResult McpServer::get_initialize_result() const {
    InitializeResult result;

    // protocol_version：建议使用 negotiated version（你 types.h 里定义了 DEFAULT_NEGOTIATED_VERSION）
    result.protocol_version = std::string(DEFAULT_NEGOTIATED_VERSION);

    {
        std::shared_lock<std::shared_mutex> cap_lock(capabilities_mutex_);
        result.capabilities = capabilities_;
    }

    result.server_info = server_info_;
    return result;
}

void McpServer::set_capabilities(const ServerCapabilities& capabilities) {
    std::unique_lock<std::shared_mutex> cap_lock(capabilities_mutex_);
    capabilities_ = capabilities;
}

// ===== Tools =====

void McpServer::register_tool(const Tool& tool, ToolHandler handler) {
    std::unique_lock<std::shared_mutex> lock(tools_mutex_);

    if (tools_.find(tool.name) != tools_.end()) {
        throw std::runtime_error("Tool already registered: " + tool.name);
    }

    tools_[tool.name] = ToolEntry{tool, std::move(handler)};
}

std::vector<Tool> McpServer::list_tools() const {
    std::shared_lock<std::shared_mutex> lock(tools_mutex_);

    std::vector<Tool> result;
    result.reserve(tools_.size());

    for (const auto& [name, entry] : tools_) {
        (void)name;
        result.push_back(entry.tool);
    }

    return result;
}

ToolResult McpServer::call_tool(const std::string& name, const json& arguments) const {
    ToolHandler handler;

    // 1) 锁内只查找并拷贝 handler
    {
        std::shared_lock<std::shared_mutex> lock(tools_mutex_);
        auto it = tools_.find(name);
        if (it == tools_.end()) {
            throw std::runtime_error("Tool not found: " + name);
        }
        handler = it->second.handler; // 拷贝出来，锁外执行
    }

    MCP_LOG_INFO("Use Tool: {}", name);

    // 2) 锁内拷贝 SSE callback，锁外调用
    McpServer::SseEventCallback cb;
    {
        std::shared_lock<std::shared_mutex> sse_lock(sse_mutex_);
        cb = sse_callback_;
    }

    // 推送工具调用开始事件
    emit_sse_event(cb, json({
        {"type", "tool_call_start"},
        {"tool", name},
        {"arguments", arguments},
        {"timestamp", static_cast<std::int64_t>(std::time(nullptr))}
    }));

    try {
        // 3) 锁外执行 handler
        auto result = handler(arguments);

        // 推送工具调用完成事件
        emit_sse_event(cb, json({
            {"type", "tool_call_end"},
            {"tool", name},
            {"success", !result.is_error},
            {"timestamp", static_cast<std::int64_t>(std::time(nullptr))}
        }));

        return result;
    } catch (const std::exception& e) {
        // 推送工具调用错误事件
        emit_sse_event(cb, json({
            {"type", "tool_call_error"},
            {"tool", name},
            {"error", e.what()},
            {"timestamp", static_cast<std::int64_t>(std::time(nullptr))}
        }));

        ToolResult error_result;
        error_result.is_error = true;

        ContentItem item;
        item.type = "text";
        item.text = std::string("Error calling tool: ") + e.what();
        error_result.content.push_back(std::move(item));

        return error_result;
    }
}

bool McpServer::has_tool(const std::string& name) const {
    std::shared_lock<std::shared_mutex> lock(tools_mutex_);
    return tools_.find(name) != tools_.end();
}

// ===== Resources =====

void McpServer::register_resource(const Resource& resource, ResourceProvider provider) {
    std::unique_lock<std::shared_mutex> lock(resources_mutex_);

    if (resources_.find(resource.uri) != resources_.end()) {
        throw std::runtime_error("Resource already registered: " + resource.uri);
    }

    resources_[resource.uri] = ResourceEntry{resource, std::move(provider)};
}

std::vector<Resource> McpServer::list_resources() const {
    std::shared_lock<std::shared_mutex> lock(resources_mutex_);

    std::vector<Resource> result;
    result.reserve(resources_.size());

    for (const auto& [uri, entry] : resources_) {
        (void)uri;
        result.push_back(entry.resource);
    }

    return result;
}

ResourceContent McpServer::read_resource(const std::string& uri) const {
    ResourceProvider provider;

    // 锁内查找 provider，锁外执行
    {
        std::shared_lock<std::shared_mutex> lock(resources_mutex_);
        auto it = resources_.find(uri);
        if (it == resources_.end()) {
            throw std::runtime_error("Resource not found: " + uri);
        }
        provider = it->second.provider;
    }

    MCP_LOG_INFO("Use Resource: {}", uri);

    return provider(uri);
}

bool McpServer::has_resource(const std::string& uri) const {
    std::shared_lock<std::shared_mutex> lock(resources_mutex_);
    return resources_.find(uri) != resources_.end();
}

// ===== Prompts =====

void McpServer::register_prompt(const Prompt& prompt, PromptGenerator generator) {
    std::unique_lock<std::shared_mutex> lock(prompts_mutex_);

    if (prompts_.find(prompt.name) != prompts_.end()) {
        throw std::runtime_error("Prompt already registered: " + prompt.name);
    }

    prompts_[prompt.name] = PromptEntry{prompt, std::move(generator)};
}

std::vector<Prompt> McpServer::list_prompts() const {
    std::shared_lock<std::shared_mutex> lock(prompts_mutex_);

    std::vector<Prompt> result;
    result.reserve(prompts_.size());

    for (const auto& [name, entry] : prompts_) {
        (void)name;
        result.push_back(entry.prompt);
    }

    return result;
}

std::vector<PromptMessage> McpServer::get_prompt(const std::string& name, const json& arguments) const {
    PromptGenerator generator;

    // 锁内查找 generator，锁外执行
    {
        std::shared_lock<std::shared_mutex> lock(prompts_mutex_);
        auto it = prompts_.find(name);
        if (it == prompts_.end()) {
            throw std::runtime_error("Prompt not found: " + name);
        }
        generator = it->second.generator;
    }

    MCP_LOG_INFO("Use Prompt: {}", name);
    return generator(arguments);
}

bool McpServer::has_prompt(const std::string& name) const {
    std::shared_lock<std::shared_mutex> lock(prompts_mutex_);
    return prompts_.find(name) != prompts_.end();
}

void McpServer::set_sse_callback(SseEventCallback callback) {
    std::unique_lock<std::shared_mutex> lock(sse_mutex_);
    sse_callback_ = std::move(callback);
}

} // namespace mcp