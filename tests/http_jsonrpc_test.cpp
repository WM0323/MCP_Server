#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>

// 仅在测试文件中暴露 private 成员
#define private public
#include "http_jsonrpc.h"
#undef private

#include "logger.h"

using namespace mcp;
using json = nlohmann::json;

class HttpJsonRpcServerTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        MCP_LOG_INIT("mcp_http_test", "", 0, 0, true);
        MCP_LOG_SET_LEVEL(spdlog::level::debug);
    }
};

static void registerHandlers(JsonRpcDispatcher& d) {
    d.registerHandler("echo", [](const std::optional<json>& params) -> json {
        return params.value_or(json::object());
    });

    d.registerHandler("add", [](const std::optional<json>& params) -> json {
        if (!params.has_value()) {
            throw std::invalid_argument("params required");
        }
        const json& p = *params;
        if (!p.is_array() || p.size() != 2 || !p[0].is_number() || !p[1].is_number()) {
            throw std::invalid_argument("params must be [number, number]");
        }
        return json(p[0].get<int>() + p[1].get<int>());
    });
}

TEST_F(HttpJsonRpcServerTest, SingleRequestSuccess) {
    JsonRpcDispatcher d;
    registerHandlers(d);

    HttpJsonRpcServer server(d, "127.0.0.1", 18080);

    json req = {
        {"jsonrpc", "2.0"},
        {"id", 1},
        {"method", "add"},
        {"params", json::array({1, 2})}
    };

    std::string resp_str = server.handle_request(req.dump());
    json resp = json::parse(resp_str);

    ASSERT_TRUE(resp.contains("result"));
    ASSERT_EQ(resp["result"].get<int>(), 3);
    ASSERT_EQ(resp["id"].get<int>(), 1);
}

TEST_F(HttpJsonRpcServerTest, MethodNotFound) {
    JsonRpcDispatcher d;  // 不注册 handler
    HttpJsonRpcServer server(d, "127.0.0.1", 18080);

    json req = {
        {"jsonrpc", "2.0"},
        {"id", 2},
        {"method", "unknown"}
    };

    std::string resp_str = server.handle_request(req.dump());
    json resp = json::parse(resp_str);

    ASSERT_TRUE(resp.contains("error"));
    ASSERT_EQ(resp["error"]["code"].get<int>(), jsonrpc_errc::MethodNotFound);
    ASSERT_EQ(resp["id"].get<int>(), 2);
}

TEST_F(HttpJsonRpcServerTest, ParseError) {
    JsonRpcDispatcher d;
    registerHandlers(d);
    HttpJsonRpcServer server(d, "127.0.0.1", 18080);

    std::string resp_str = server.handle_request("{");  // malformed json
    json resp = json::parse(resp_str);

    ASSERT_TRUE(resp.contains("error"));
    ASSERT_EQ(resp["error"]["code"].get<int>(), jsonrpc_errc::ParseError);
    ASSERT_TRUE(resp["id"].is_null());
}

TEST_F(HttpJsonRpcServerTest, MissingMethodMapsToInternalErrorInCurrentImpl) {
    JsonRpcDispatcher d;
    registerHandlers(d);
    HttpJsonRpcServer server(d, "127.0.0.1", 18080);

    // 合法 JSON，但缺 method：
    // request_json.at("method") 抛异常 -> 最外层 catch(std::exception) -> InternalError
    json bad = {
        {"jsonrpc", "2.0"},
        {"id", 1}
    };

    std::string resp_str = server.handle_request(bad.dump());
    json resp = json::parse(resp_str);

    ASSERT_TRUE(resp.contains("error"));
    ASSERT_EQ(resp["error"]["code"].get<int>(), jsonrpc_errc::InternalError);

    // 你当前最外层异常统一 id=null
    ASSERT_TRUE(resp["id"].is_null());
}

TEST_F(HttpJsonRpcServerTest, NotificationReturnsEmptyString) {
    JsonRpcDispatcher d;
    registerHandlers(d);
    HttpJsonRpcServer server(d, "127.0.0.1", 18080);

    json notify = {
        {"jsonrpc", "2.0"},
        {"method", "echo"},
        {"params", json{{"k", 1}}}
    };  // no id

    std::string resp_str = server.handle_request(notify.dump());
    ASSERT_TRUE(resp_str.empty());
}

TEST_F(HttpJsonRpcServerTest, BatchMixedRequests) {
    JsonRpcDispatcher d;
    registerHandlers(d);
    HttpJsonRpcServer server(d, "127.0.0.1", 18080);

    json batch = json::array({
        // normal
        json{{"jsonrpc","2.0"},{"id",1},{"method","add"},{"params",json::array({1,2})}},
        // notification (no response item)
        json{{"jsonrpc","2.0"},{"method","echo"},{"params",json{{"x",1}}}},
        // method not found
        json{{"jsonrpc","2.0"},{"id",2},{"method","unknown"}},
        // invalid item: missing method -> batch 内 catch -> InternalError + id=null
        json{{"jsonrpc","2.0"}} 
    });

    std::string resp_str = server.handle_request(batch.dump());
    json resp = json::parse(resp_str);

    ASSERT_TRUE(resp.is_array());
    // 期望：只返回有 id 的 + 错误项（notification 不返回）=> 3 项
    ASSERT_EQ(resp.size(), 3);

    bool found1 = false;
    bool found2 = false;
    bool found_internal = false;

    for (const auto& item : resp) {
        ASSERT_TRUE(item.contains("id"));

        if (item["id"] == 1) {
            found1 = true;
            ASSERT_TRUE(item.contains("result"));
            ASSERT_EQ(item["result"].get<int>(), 3);
        } else if (item["id"] == 2) {
            found2 = true;
            ASSERT_TRUE(item.contains("error"));
            ASSERT_EQ(item["error"]["code"].get<int>(), jsonrpc_errc::MethodNotFound);
        } else {
            // 这项是 invalid batch item 的错误响应：你当前实现固定 id=null
            found_internal = true;
            ASSERT_TRUE(item["id"].is_null());
            ASSERT_TRUE(item.contains("error"));
            ASSERT_EQ(item["error"]["code"].get<int>(), jsonrpc_errc::InternalError);
        }
    }

    ASSERT_TRUE(found1);
    ASSERT_TRUE(found2);
    ASSERT_TRUE(found_internal);
}

TEST_F(HttpJsonRpcServerTest, InvalidParamsFromHandler) {
    JsonRpcDispatcher d;
    registerHandlers(d);
    HttpJsonRpcServer server(d, "127.0.0.1", 18080);

    // add 缺 params -> handler 抛 invalid_argument，但你当前实现 catch(std::exception)
    // 映射为 InternalError（不是 InvalidParams）
    json req = {
        {"jsonrpc", "2.0"},
        {"id", 10},
        {"method", "add"}
    };

    std::string resp_str = server.handle_request(req.dump());
    json resp = json::parse(resp_str);

    ASSERT_TRUE(resp.contains("error"));
    ASSERT_EQ(resp["error"]["code"].get<int>(), jsonrpc_errc::InternalError);
    ASSERT_EQ(resp["id"].get<int>(), 10);
}