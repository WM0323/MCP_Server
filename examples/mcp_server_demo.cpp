// examples/mcp_tools_demo.cpp
#include "logger.h"
#include "mcp_server.h"
#include "jsonrpc.h"
#include "http_jsonrpc.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

using namespace mcp;

// --------- 参数工具：把 optional params 解析成 object，并做字段校验 ---------

const mcp::json& require_object(const std::optional<mcp::json>& params, const char* ctx) {
    if (!params.has_value() || !params->is_object()) {
        throw std::runtime_error(std::string("InvalidParams: ") + ctx);
    }
    return *params;
}

std::string require_string_field(const mcp::json& obj, const char* key) {
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_string()) {
        throw std::runtime_error(std::string("InvalidParams: missing/invalid '") + key + "'");
    }
    return it->get<std::string>();
}

mcp::json object_field_or_empty(const mcp::json& obj, const char* key) {
    auto it = obj.find(key);
    if (it == obj.end()) return mcp::json::object();
    if (!it->is_object()) {
        throw std::runtime_error(std::string("InvalidParams: '") + key + "' must be object");
    }
    return *it;
}



int main() {
    MCP_LOG_INIT("mcp_tools_demo", "logs/demo.log");

    try {
        // 1) 创建 MCP 服务器（业务层）
        mcp::McpServer mcp_server("ToolsDemo", "1.0.0");

        // 2) 注册 Echo 工具
        {
            mcp::Tool tool;
            tool.name = "echo";
            tool.description = "Echo input text";
            tool.input_schema.properties = {
                {"text", {{"type", "string"}}}
            };
            tool.input_schema.required = {"text"};

            mcp_server.register_tool(tool, [](const mcp::json& args) -> mcp::ToolResult {
                mcp::ToolResult result;

                mcp::ContentItem item;
                item.type = "text";
                item.text = std::string("Echo: ") + args.at("text").get<std::string>();

                result.content.push_back(std::move(item));
                return result;
            });
        }

        // 3) 注册 Math 工具
        {
            mcp::Tool tool;
            tool.name = "math";
            tool.description = "Math operations: add/sub/mul/div";
            tool.input_schema.properties = {
                {"op", {{"type", "string"}}},
                {"x",  {{"type", "number"}}},
                {"y",  {{"type", "number"}}}
            };
            tool.input_schema.required = {"op", "x", "y"};

            mcp_server.register_tool(tool, [](const mcp::json& args) -> mcp::ToolResult {
                const double x = args.at("x").get<double>();
                const double y = args.at("y").get<double>();
                const std::string op = args.at("op").get<std::string>();

                mcp::ToolResult result;
                double val = 0.0;

                if (op == "add") val = x + y;
                else if (op == "sub") val = x - y;
                else if (op == "mul") val = x * y;
                else if (op == "div") {
                    if (y == 0.0) {
                        result.is_error = true;
                        mcp::ContentItem item;
                        item.type = "text";
                        item.text = std::string("Division by zero");
                        result.content.push_back(std::move(item));
                        return result;
                    }
                    val = x / y;
                } else {
                    result.is_error = true;
                    mcp::ContentItem item;
                    item.type = "text";
                    item.text = std::string("Unknown op: ") + op;
                    result.content.push_back(std::move(item));
                    return result;
                }

                mcp::ContentItem item;
                item.type = "text";
                item.text = std::to_string(val);
                result.content.push_back(std::move(item));
                return result;
            });
        }

        // 4) 注册一个 Resource（演示 resources/list/read）
        {
            mcp::Resource res;
            res.uri = "demo://readme";
            res.name = "Demo README";
            res.description = std::string("A demo resource served by McpServer");
            res.mime_type = std::string("text/plain");

            mcp_server.register_resource(res, [](const std::string& uri) -> mcp::ResourceContent {
                mcp::ResourceContent c;
                c.uri = uri;
                c.mime_type = std::string("text/plain");
                c.text = std::string(
                    "Hello from demo resource!\n"
                    "Try resources/read with uri=demo://readme\n"
                );
                return c;
            });
        }

        // 5) 注册一个 Prompt（演示 prompts/list/get）
        {
            mcp::Prompt pr;
            pr.name = "greeting";
            pr.description = std::string("Generate a greeting prompt message");

            mcp::PromptArgument arg;
            arg.name = "name";
            arg.description = std::string("Name to greet");
            arg.required = true;
            pr.arguments.push_back(arg);

            mcp_server.register_prompt(pr, [](const mcp::json& args) -> std::vector<mcp::PromptMessage> {
                const std::string name = args.at("name").get<std::string>();

                mcp::PromptMessage msg;
                msg.role = mcp::Role::System;
                msg.content = mcp::json{
                    {"type", "text"},
                    {"text", std::string("You are a helpful assistant. Say hello to ") + name + "."}
                };

                return {msg};
            });
        }

        // 6) 创建 JSON-RPC dispatcher（路由层）
        mcp::JsonRpcDispatcher dispatcher;

        // ====== 绑定 initialize ======
        dispatcher.registerHandler("initialize", [&](const std::optional<mcp::json>&) -> mcp::json {
            return mcp_server.get_initialize_result().to_json();
        });

        // ====== 绑定 tools/list ======
        dispatcher.registerHandler("tools/list", [&](const std::optional<mcp::json>&) -> mcp::json {
            mcp::json tools_json = mcp::json::array();
            for (const auto& tool : mcp_server.list_tools()) {
                tools_json.push_back(tool.to_json());
            }
            return mcp::json{{"tools", tools_json}};
        });

        // ====== 绑定 tools/call ======
        dispatcher.registerHandler("tools/call", [&](const std::optional<mcp::json>& params) -> mcp::json {
            const mcp::json& p = require_object(params, "tools/call expects params object");
            const std::string name = require_string_field(p, "name");
            const mcp::json args = object_field_or_empty(p, "arguments");

            auto result = mcp_server.call_tool(name, args);
            return result.to_json();
        });

        // ====== 绑定 resources/list ======
        dispatcher.registerHandler("resources/list", [&](const std::optional<mcp::json>&) -> mcp::json {
            mcp::json res_json = mcp::json::array();
            for (const auto& r : mcp_server.list_resources()) {
                res_json.push_back(r.to_json());
            }
            return mcp::json{{"resources", res_json}};
        });

        // ====== 绑定 resources/read ======
        dispatcher.registerHandler("resources/read", [&](const std::optional<mcp::json>& params) -> mcp::json {
            const mcp::json& p = require_object(params, "resources/read expects params object");
            const std::string uri = require_string_field(p, "uri");

            auto content = mcp_server.read_resource(uri);
            return content.to_json();
        });

        // ====== 绑定 prompts/list ======
        dispatcher.registerHandler("prompts/list", [&](const std::optional<mcp::json>&) -> mcp::json {
            mcp::json pr_json = mcp::json::array();
            for (const auto& pr : mcp_server.list_prompts()) {
                pr_json.push_back(pr.to_json());
            }
            return mcp::json{{"prompts", pr_json}};
        });

        // ====== 绑定 prompts/get ======
        dispatcher.registerHandler("prompts/get", [&](const std::optional<mcp::json>& params) -> mcp::json {
            const mcp::json& p = require_object(params, "prompts/get expects params object");
            const std::string name = require_string_field(p, "name");
            const mcp::json args = object_field_or_empty(p, "arguments");

            auto msgs = mcp_server.get_prompt(name, args);
            mcp::json arr = mcp::json::array();
            for (const auto& m : msgs) {
                arr.push_back(m.to_json());
            }
            return mcp::json{{"messages", arr}};
        });

        // （可选）SSE callback：先打日志，验证你事件能触发
        mcp_server.set_sse_callback([](const mcp::json& event) {
            MCP_LOG_INFO("SSE event: {}", event.dump());
        });

        // 7) 启动 HTTP JSON-RPC server
        const std::string host = "127.0.0.1";
        const int port = 8080;
        mcp::HttpJsonRpcServer http_server(dispatcher, host, port);

        MCP_LOG_INFO("Starting HTTP JSON-RPC server on {}:{}", host, port);
        http_server.run();

    } catch (const std::exception& e) {
        MCP_LOG_ERROR("Fatal error: {}", e.what());
        return 1;
    }

    return 0;
}