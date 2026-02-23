#include "jsonrpc.h"
#include "logger.h"

#include <gtest/gtest.h>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace mcp;

class StdioJsonRpcServerTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        MCP_LOG_INIT("mcp_test", "", 0, 0, true);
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

static std::string makeFrame(const json& obj) {
    std::string payload = obj.dump();
    std::ostringstream os;
    os << "Content-Length: " << payload.size() << "\r\n\r\n" << payload;
    return os.str();
}

static json parseFirstFramePayload(const std::string& framed) {
    const std::string header = "Content-Length:";
    auto header_pos = framed.find(header);
    if (header_pos == std::string::npos) return json();

    auto eol = framed.find("\r\n", header_pos);
    if (eol == std::string::npos) return json();

    auto sep = framed.find("\r\n\r\n", eol);
    if (sep == std::string::npos) return json();

    std::string len_str = framed.substr(header_pos + header.size(),
                                        eol - (header_pos + header.size()));
    size_t pos = len_str.find_first_not_of(' ');
    if (pos != std::string::npos) len_str = len_str.substr(pos);

    size_t content_length = static_cast<size_t>(std::stoul(len_str));
    std::string payload = framed.substr(sep + 4, content_length);
    return json::parse(payload);
}

TEST_F(StdioJsonRpcServerTest, BasicSuccess) {
    JsonRpcDispatcher d;
    registerHandlers(d);

    std::stringstream in;
    std::stringstream out;

    json req = {
        {"jsonrpc", "2.0"},
        {"id", 1},
        {"method", "add"},
        {"params", json::array({1, 2})}
    };
    in << makeFrame(req);

    StdioJsonRpcServer server(d, in, out);
    server.run();

    auto resp_json = parseFirstFramePayload(out.str());
    ASSERT_TRUE(resp_json.contains("result"));
    ASSERT_EQ(resp_json["result"].get<int>(), 3);
}

TEST_F(StdioJsonRpcServerTest, MethodNotFound) {
    JsonRpcDispatcher d;  // 不注册任何 handler

    std::stringstream in;
    std::stringstream out;

    json req = {
        {"jsonrpc", "2.0"},
        {"id", 2},
        {"method", "unknown"}
    };
    in << makeFrame(req);

    StdioJsonRpcServer server(d, in, out);
    server.run();

    auto resp_json = parseFirstFramePayload(out.str());
    ASSERT_TRUE(resp_json.contains("error"));
    ASSERT_EQ(resp_json["error"]["code"].get<int>(), jsonrpc_errc::MethodNotFound);
}

TEST_F(StdioJsonRpcServerTest, InvalidRequestAndParseError) {
    JsonRpcDispatcher d;
    registerHandlers(d);

    std::stringstream in;
    std::stringstream out;

    // Invalid Request: missing method
    json bad = {
        {"jsonrpc", "2.0"},
        {"id", 1}
    };
    in << makeFrame(bad);

    StdioJsonRpcServer server(d, in, out);
    server.run();

    auto resp_json1 = parseFirstFramePayload(out.str());
    ASSERT_TRUE(resp_json1.contains("error"));
    ASSERT_EQ(resp_json1["error"]["code"].get<int>(), jsonrpc_errc::InvalidRequest);

    // Parse Error: invalid json
    std::stringstream in2;
    std::stringstream out2;
    const std::string invalid_json = "{";

    std::ostringstream os;
    os << "Content-Length: " << invalid_json.size() << "\r\n\r\n" << invalid_json;
    in2 << os.str();

    JsonRpcDispatcher d2;
    StdioJsonRpcServer server2(d2, in2, out2);
    server2.run();

    auto written = out2.str();
    ASSERT_NE(std::string::npos, written.find("Content-Length:"));

    auto resp_json2 = parseFirstFramePayload(written);
    ASSERT_TRUE(resp_json2.contains("error"));
    ASSERT_EQ(resp_json2["error"]["code"].get<int>(), jsonrpc_errc::ParseError);
}

TEST_F(StdioJsonRpcServerTest, NotificationNoResponse) {
    JsonRpcDispatcher d;
    registerHandlers(d);

    std::stringstream in;
    std::stringstream out;

    json notify = {
        {"jsonrpc", "2.0"},
        {"method", "echo"},
        {"params", json{{"k", 1}}}
    };
    in << makeFrame(notify);

    StdioJsonRpcServer server(d, in, out);
    server.run();

    ASSERT_TRUE(out.str().empty());
}

TEST_F(StdioJsonRpcServerTest, OptionalParamsMissingIsNullopt) {
    JsonRpcDispatcher d;
    registerHandlers(d);

    std::stringstream in;
    std::stringstream out;

    json req = {
        {"jsonrpc", "2.0"},
        {"id", 3},
        {"method", "echo"}  // no params
    };
    in << makeFrame(req);

    StdioJsonRpcServer server(d, in, out);
    server.run();

    auto resp_json = parseFirstFramePayload(out.str());
    ASSERT_TRUE(resp_json.contains("result"));
    ASSERT_TRUE(resp_json["result"].is_object());
    ASSERT_TRUE(resp_json["result"].empty());
}

TEST_F(StdioJsonRpcServerTest, InvalidParamsFromHandler) {
    JsonRpcDispatcher d;
    registerHandlers(d);

    std::stringstream in;
    std::stringstream out;

    json req = {
        {"jsonrpc", "2.0"},
        {"id", 4},
        {"method", "add"}  // missing params -> invalid_argument
    };
    in << makeFrame(req);

    StdioJsonRpcServer server(d, in, out);
    server.run();

    auto resp_json = parseFirstFramePayload(out.str());
    ASSERT_TRUE(resp_json.contains("error"));
    ASSERT_EQ(resp_json["error"]["code"].get<int>(), jsonrpc_errc::InvalidParams);
}