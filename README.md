# MCP Server

Modern MCP (Model Context Protocol) server implemented in C++17, providing tools, resources, and prompts over HTTP and stdio JSON‑RPC.

### Features

- **MCP tools**:
  - `echo`: echo back a `message` string.
  - `calculate`: basic arithmetic on `a` and `b` (`add`, `subtract`, `multiply`, `divide`).
  - `get_time`: returns current system time.
  - `get_weather`: simulated weather report for a given `city`.
  - `write_file`: write arbitrary `content` to a file `path` on the server.
- **Resources**:
  - `system://info`: basic server/system information.
  - `config://server`: current server configuration (port, log level, etc.).
- **Prompts**:
  - `code_review`: builds a prompt for reviewing source code in a given `language`.
- **Transports**:
  - HTTP JSON‑RPC server (with SSE event streams).
  - Stdio JSON‑RPC server.

---

## Build

This project uses CMake and vcpkg for dependency management.

**Dependencies (via vcpkg):**

- `curl`
- `nlohmann-json`
- `spdlog`
- `httplib`
- `gtest` (for tests)

**Configure and build (Linux/macOS):**

```bash
git clone <this-repo-url> mcp_server
cd mcp_server

# Configure with vcpkg toolchain
cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/vcpkg/scripts/buildsystems/vcpkg.cmake \
  -DCMAKE_BUILD_TYPE=Release

cmake --build build --target mcp_server
```

The main executable will be built as `mcp_server` in the `build` tree (exact path may vary by generator).

---

## Configuration

Default configuration is in `config/server.json`:

```json
{
  "server": {
    "port": 8080
  },
  "logging": {
    "log_file_path": "/tmp/mcp_server.log",
    "log_level": "debug",
    "log_file_size": 52428800,
    "log_file_count": 5,
    "log_console_output": true
  }
}
```

You can point the server to an alternative config file with:

```bash
./build/src/mcp_server --config /path/to/config.json
```

---

## Running the server

From the project root after building:

```bash
# HTTP JSON-RPC server only
./build/src/mcp_server --mode http --port 8080

# Stdio JSON-RPC server only
./build/src/mcp_server --mode stdio

# Both HTTP and stdio
./build/src/mcp_server --mode both --port 8080
```

**Common options:**

- `--mode`: `http` (default), `stdio`, or `both`.
- `--config FILE`: path to configuration JSON (defaults to `../../config/server.json` relative to the binary).
- `--host HOST`: HTTP bind address (default `0.0.0.0`).
- `--port PORT`: HTTP port (default from config file).

Run:

```bash
./build/src/mcp_server --help
```

to see the full usage text.

---

## HTTP JSON‑RPC overview

When running in HTTP mode, the server exposes:

- **JSON‑RPC**: main HTTP endpoint (path is defined in the `HttpJsonRpcServer` implementation, typically something like `/json-rpc`).
- **Server‑Sent Events (SSE)**:
  - `/sse/events`: periodic server status events.
  - `/sse/tool_calls`: stream of tool call events.

Supported JSON‑RPC methods include:

- `initialize`
- `tools/list`, `tools/call`
- `resources/list`, `resources/read`
- `prompts/list`, `prompts/get`

Your MCP client (e.g., an IDE or automation framework) should call these methods following the MCP specification.

---

## Running tests

If GoogleTest is available via vcpkg, tests are enabled via CTest:

```bash
cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/vcpkg/scripts/buildsystems/vcpkg.cmake

cmake --build build
cd build
ctest
```

---

## License

This project is licensed under the MIT License – see the [LICENSE](LICENSE) file for details.

