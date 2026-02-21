#pragma once

#include <nlohmann/json.hpp>

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <iostream>
#include <shared_mutex>

namespace mcp {
    
using json = nlohmann::json;

struct JsonRpcError {
    int code;
    std::string message;
    std::optional<json> data;
};
// JSON-RPC 2.0 请求类型
struct JsonRpcRequest {
    std::string jsonrpc = "2.0";
    std::optional<json> id;
    std::string method;
    std::optional<json> params;//params 是可选字段
};

struct JsonRpcResponse {
    std::string jsonrpc = "2.0";
    json id;
    std::optional<json> result;
    std::optional<JsonRpcError> error;
};

class JsonRpcDispatcher {
public:
    // 变更点（原因）：
    // JSON-RPC 2.0 中 params 字段是 optional（可能不存在），因此 handler 也应接受 optional。
    using Handler = std::function<json(const std::optional<json>& params)>;

    // 注册一个方法处理器（建议在服务启动阶段完成注册）
    void registerHandler(const std::string& method, Handler handler);

    // 检查方法是否已注册
    bool hasHandler(const std::string& method) const;

    // 调用已注册的方法（找不到方法或 handler 异常时可能抛异常）
    // 变更点（原因）：params 是 optional，以表达“无参数”的合法情况
    json call(const std::string& method, const std::optional<json>& params) const;

private:
    // 线程安全策略（说明）：
    // - handlers_ 是共享路由表：读多写少
    // - registerHandler(): unique_lock
    // - hasHandler()/call(): shared_lock
    //即使在const成员函数中，mutable也允许修改这个锁；
    //读写锁,允许多个线程并发读取 handlers_,注册时独占
    mutable std::shared_mutex mutex_;
    std::unordered_map<std::string, Handler> handlers_;
};

//stdio + Content-Length 封包的 JSON-RPC 服务器
class StdioJsonRpcServer {
public:
    /* 变更点（原因):
    StdioJsonRpcServer 不能按值保存 dispatcher，否则会复制 handlers_，导致外部注册的 handler
    无法反映到 server 内部。这里用引用，保证 server 与外部共享同一个 dispatcher
    */
    explicit StdioJsonRpcServer(JsonRpcDispatcher& dispatcher);

    StdioJsonRpcServer(JsonRpcDispatcher& dispatcher, std::istream& in,
                     std::ostream& out);

    // 阻塞运行：循环读取请求并输出响应
    void run();            

private:
    // 方法路由与调用分发器（共享，不拷贝）
    JsonRpcDispatcher& dispatcher_;

    // 输入输出流（构造函数注入，便于测试）
    std::istream& in_;
    std::ostream& out_;

    // 从输入流读取一条完整的 JSON-RPC 消息体（依据 Content-Length）
    bool readMessage(std::string& out_body);

    // 将 JSON 消息写到输出流，并附带 Content-Length 头
    void writeMessage(const json& msg);

    // 处理单个请求
    JsonRpcResponse handleRequest(const JsonRpcRequest& req);
};

// 常用错误码
namespace jsonrpc_errc {
constexpr int ParseError = -32700;
constexpr int InvalidRequest = -32600;
constexpr int MethodNotFound = -32601;
constexpr int InvalidParams = -32602;
constexpr int InternalError = -32603;
// 应用自定义错误建议使用 -32000 ~ -32099
}  // namespace jsonrpc_errc


}