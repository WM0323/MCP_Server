/**
 * @file test_http_jsonrpc_integration.cpp
 * @brief HTTP JSON-RPC 端到端集成测试（不需要手动 curl）
 */

#include <gtest/gtest.h>

#include "http_jsonrpc.h"
#include "jsonrpc.h"
#include "mcp_server.h"
#include "types.h"

#include <httplib.h>
#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <thread>

using namespace mcp;
using json = nlohmann::json;

namespace {

constexpr const char* kHost = "127.0.0.1";
constexpr int kPort = 18080;  // 避免和你平时 8080 冲突

// 在 demo 里你已经写过绑定，这里测试里也做一份“最小绑定”即可
void bind_all_methods(JsonRpcDispatcher& dispatcher, McpServer& server) {
    // initialize
    dispatcher.registerHandler("initialize", [&](const std::optional<json>&) -> json {
        return server.get_initialize_result().to_json();
    });

    // tools/list
    dispatcher.registerHandler("tools/list", [&](const std::optional<json>&) -> json {
        json arr = json::array();
        for (const auto& t : server.list_tools()) arr.push_back(t.to_json());
        return json{{"tools", arr}};
    });

    // tools/call
    dispatcher.registerHandler("tools/call", [&](const std::optional<json>& params) -> json {
        if (!params.has_value() || !params->is_object()) throw std::runtime_error("InvalidParams: tools/call");
        const json& p = *params;
        const std::string name = p.at("name").get<std::string>();
        json args = p.value("arguments", json::object());
        return server.call_tool(name, args).to_json();
    });

    // resources/list
    dispatcher.registerHandler("resources/list", [&](const std::optional<json>&) -> json {
        json arr = json::array();
        for (const auto& r : server.list_resources()) arr.push_back(r.to_json());
        return json{{"resources", arr}};
    });

    // resources/read
    dispatcher.registerHandler("resources/read", [&](const std::optional<json>& params) -> json {
        if (!params.has_value() || !params->is_object()) throw std::runtime_error("InvalidParams: resources/read");
        const json& p = *params;
        const std::string uri = p.at("uri").get<std::string>();
        return server.read_resource(uri).to_json();
    });

    // prompts/list
    dispatcher.registerHandler("prompts/list", [&](const std::optional<json>&) -> json {
        json arr = json::array();
        for (const auto& pr : server.list_prompts()) arr.push_back(pr.to_json());
        return json{{"prompts", arr}};
    });

    // prompts/get
    dispatcher.registerHandler("prompts/get", [&](const std::optional<json>& params) -> json {
        if (!params.has_value() || !params->is_object()) throw std::runtime_error("InvalidParams: prompts/get");
        const json& p = *params;
        const std::string name = p.at("name").get<std::string>();
        json args = p.value("arguments", json::object());

        auto msgs = server.get_prompt(name, args);
        json arr = json::array();
        for (const auto& m : msgs) arr.push_back(m.to_json());
        return json{{"messages", arr}};
    });
}

json post_jsonrpc(httplib::Client& cli, const json& body, int expected_status = 200) {
    auto res = cli.Post("/jsonrpc", body.dump(), "application/json");
    EXPECT_TRUE(res != nullptr);
    EXPECT_EQ(res->status, expected_status);

    if (expected_status == 204) {
        return json(); // empty
    }
    return json::parse(res->body);
}

} // namespace

class HttpJsonRpcIntegrationTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 1) 业务层
        server = std::make_unique<McpServer>("TestSrv", "0.1");

        // 注册一个 echo tool
        Tool echo;
        echo.name = "echo";
        echo.description = "echo";
        server->register_tool(echo, [](const json& args) -> ToolResult {
            ToolResult r;
            ContentItem item;
            item.type = "text";
            item.text = args.value("text", "");
            r.content.push_back(std::move(item));
            return r;
        });

        // 注册一个 resource
        Resource res;
        res.uri = "demo://x";
        res.name = "x";
        server->register_resource(res, [](const std::string& uri) -> ResourceContent {
            ResourceContent c;
            c.uri = uri;
            c.text = std::string("hello");
            return c;
        });

        // 注册一个 prompt
        Prompt pr;
        pr.name = "greeting";
        server->register_prompt(pr, [](const json& args) -> std::vector<PromptMessage> {
            PromptMessage m;
            m.role = Role::System;
            m.content = json{{"type","text"},{"text", std::string("hi ") + args.at("name").get<std::string>()}};
            return {m};
        });

        // 2) dispatcher + 绑定
        bind_all_methods(dispatcher, *server);

        // 3) HTTP server（开线程 run）
        http_server = std::make_unique<HttpJsonRpcServer>(dispatcher, kHost, kPort);

        running = true;
        server_thread = std::thread([&] {
            try {
                http_server->run(); // 阻塞
            } catch (...) {
                // run 失败时也让测试退出
            }
        });

        // 4) 等待服务就绪：轮询 /health
        httplib::Client cli(kHost, kPort);
        cli.set_connection_timeout(0, 200000); // 200ms
        cli.set_read_timeout(0, 200000);

        for (int i = 0; i < 30; ++i) {
            if (auto res = cli.Get("/health"); res && res->status == 200) {
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        FAIL() << "HTTP server did not become ready in time";
    }

    void TearDown() override {
        if (http_server) {
            http_server->stop();
        }
        if (server_thread.joinable()) {
            server_thread.join();
        }
        http_server.reset();
        server.reset();
    }

    std::unique_ptr<McpServer> server;
    JsonRpcDispatcher dispatcher;
    std::unique_ptr<HttpJsonRpcServer> http_server;
    std::thread server_thread;
    std::atomic<bool> running{false};
};

// ------- 真正的测试用例 -------

TEST_F(HttpJsonRpcIntegrationTest, Initialize) {
    httplib::Client cli(kHost, kPort);
    json req = {{"jsonrpc","2.0"},{"id",1},{"method","initialize"}};
    json resp = post_jsonrpc(cli, req);

    EXPECT_EQ(resp["id"], 1);
    EXPECT_TRUE(resp.contains("result"));
    EXPECT_TRUE(resp["result"].contains("serverInfo"));
}

TEST_F(HttpJsonRpcIntegrationTest, ToolsListAndCall) {
    httplib::Client cli(kHost, kPort);

    json list_req = {{"jsonrpc","2.0"},{"id",1},{"method","tools/list"}};
    json list_resp = post_jsonrpc(cli, list_req);
    EXPECT_TRUE(list_resp["result"].contains("tools"));

    json call_req = {
        {"jsonrpc","2.0"},
        {"id",2},
        {"method","tools/call"},
        {"params", {{"name","echo"},{"arguments", {{"text","hi"}}}}}
    };
    json call_resp = post_jsonrpc(cli, call_req);
    EXPECT_FALSE(call_resp["result"].value("isError", false));
    EXPECT_EQ(call_resp["result"]["content"][0]["text"], "hi");
}

TEST_F(HttpJsonRpcIntegrationTest, NotificationReturns204) {
    httplib::Client cli(kHost, kPort);

    json notify = {{"jsonrpc","2.0"},{"method","tools/list"}}; // no id
    auto res = cli.Post("/jsonrpc", notify.dump(), "application/json");
    ASSERT_TRUE(res != nullptr);
    EXPECT_EQ(res->status, 204);
    EXPECT_TRUE(res->body.empty());
}

TEST_F(HttpJsonRpcIntegrationTest, MethodNotFound) {
    httplib::Client cli(kHost, kPort);

    json req = {{"jsonrpc","2.0"},{"id",1},{"method","no/such/method"}};
    json resp = post_jsonrpc(cli, req);
    EXPECT_TRUE(resp.contains("error"));
    EXPECT_EQ(resp["error"]["code"], jsonrpc_errc::MethodNotFound);
}

TEST_F(HttpJsonRpcIntegrationTest, BatchRequest) {
    httplib::Client cli(kHost, kPort);

    json batch = json::array({
        {{"jsonrpc","2.0"},{"id",1},{"method","tools/list"}},
        {{"jsonrpc","2.0"},{"id",2},{"method","tools/call"},{"params", {{"name","echo"},{"arguments", {{"text","b"}}}}}}
    });

    auto res = cli.Post("/jsonrpc", batch.dump(), "application/json");
    ASSERT_TRUE(res != nullptr);
    ASSERT_EQ(res->status, 200);

    json resp = json::parse(res->body);
    ASSERT_TRUE(resp.is_array());
    EXPECT_EQ(resp.size(), 2);
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}