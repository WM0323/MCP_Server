#!/usr/bin/env bash
set -euo pipefail

# =======================
# Config
# =======================
BASE_URL="${BASE_URL:-http://127.0.0.1:8080}"
JSONRPC_PATH="${JSONRPC_PATH:-/jsonrpc}"
HEALTH_PATH="${HEALTH_PATH:-/health}"
INFO_PATH="${INFO_PATH:-/}"
SSE_EVENTS_PATH="${SSE_EVENTS_PATH:-/sse/events}"
SSE_TOOLCALLS_PATH="${SSE_TOOLCALLS_PATH:-/sse/tool_calls}"

JSONRPC_URL="${BASE_URL}${JSONRPC_PATH}"
HEALTH_URL="${BASE_URL}${HEALTH_PATH}"
INFO_URL="${BASE_URL}${INFO_PATH}"
SSE_EVENTS_URL="${BASE_URL}${SSE_EVENTS_PATH}"
SSE_TOOLCALLS_URL="${BASE_URL}${SSE_TOOLCALLS_PATH}"

CURL_BIN="${CURL_BIN:-curl}"
JQ_BIN="${JQ_BIN:-jq}"

TMP_DIR="${TMP_DIR:-/tmp}"
TEST_FILE="${TEST_FILE:-${TMP_DIR}/mcp_smoke_test.txt}"

# Tight timeouts to avoid hanging forever
CONNECT_TIMEOUT_S="${CONNECT_TIMEOUT_S:-1}"
TIMEOUT_S="${TIMEOUT_S:-2}"   # IMPORTANT: keep small so script fails fast on hangs

# Wait for server budget
READY_RETRIES="${READY_RETRIES:-15}"     # 15 * 0.2s = ~3s
READY_SLEEP_S="${READY_SLEEP_S:-0.2}"

# SSE windows (only used if not skipping SSE)
SSE_EVENTS_LISTEN_S="${SSE_EVENTS_LISTEN_S:-3}"
SSE_TOOLCALLS_LISTEN_S="${SSE_TOOLCALLS_LISTEN_S:-6}"

# Skip SSE if server is prone to being blocked by long connections
SKIP_SSE="${SKIP_SSE:-0}"

VERBOSE="${VERBOSE:-0}"

# =======================
# Helpers
# =======================
RED="\033[31m"
GREEN="\033[32m"
YELLOW="\033[33m"
RESET="\033[0m"

PASS_CNT=0
FAIL_CNT=0

log() { echo -e "${YELLOW}==>${RESET} $*"; }
ok()  { echo -e "${GREEN}[PASS]${RESET} $*"; PASS_CNT=$((PASS_CNT+1)); }
bad() { echo -e "${RED}[FAIL]${RESET} $*"; FAIL_CNT=$((FAIL_CNT+1)); }

require_bin() {
  local b="$1"
  if ! command -v "$b" >/dev/null 2>&1; then
    bad "Missing required command: $b"
    exit 1
  fi
}

curl_get() {
  local url="$1"
  "$CURL_BIN" -sS \
    --connect-timeout "$CONNECT_TIMEOUT_S" \
    --max-time "$TIMEOUT_S" \
    "$url"
}

curl_json() {
  local url="$1"
  local payload="$2"
  if [[ "$VERBOSE" == "1" ]]; then
    echo "POST $url"
    echo "payload: $payload"
  fi
  "$CURL_BIN" -sS \
    --connect-timeout "$CONNECT_TIMEOUT_S" \
    --max-time "$TIMEOUT_S" \
    -H 'Content-Type: application/json' \
    -d "$payload" \
    "$url"
}

assert_jq() {
  local json="$1"
  local filter="$2"
  local desc="$3"

  if ! command -v "$JQ_BIN" >/dev/null 2>&1; then
    echo "$json" | head -c 400; echo
    ok "$desc (jq not installed; skipped strict assertion)"
    return 0
  fi

  if echo "$json" | "$JQ_BIN" -e "$filter" >/dev/null 2>&1; then
    ok "$desc"
    return 0
  else
    echo "$json" | "$JQ_BIN" . 2>/dev/null || echo "$json"
    bad "$desc"
    return 1
  fi
}

assert_contains() {
  local hay="$1"
  local needle="$2"
  local desc="$3"
  if echo "$hay" | grep -qF "$needle"; then
    ok "$desc"
    return 0
  else
    echo "$hay" | head -c 600; echo
    bad "$desc (missing: $needle)"
    return 1
  fi
}

wait_server_ready() {
  log "Waiting for server to be ready: $HEALTH_URL"
  local i=0
  local body=""

  while (( i < READY_RETRIES )); do
    body="$(curl_get "$HEALTH_URL" 2>/dev/null || true)"
    if [[ -n "$body" ]]; then
      if command -v "$JQ_BIN" >/dev/null 2>&1; then
        if echo "$body" | "$JQ_BIN" -e '.status=="ok"' >/dev/null 2>&1; then
          ok "Server ready (health status ok)"
          return 0
        fi
      else
        ok "Server responded on /health (jq not installed; skipped strict check)"
        return 0
      fi
    fi
    sleep "$READY_SLEEP_S"
    i=$((i+1))
  done

  bad "Server not ready: /health hangs or does not return expected JSON within budget"

  echo -e "${YELLOW}Most likely cause:${RESET} HTTP worker threads are blocked (often by SSE long connections)."
  echo -e "${YELLOW}Quick checks:${RESET}"
  echo "  ss -lntp | grep 8080 || true"
  echo "  curl -m 2 -v $HEALTH_URL"
  echo -e "${YELLOW}Workarounds:${RESET}"
  echo "  1) Restart server (no SSE clients connected) then rerun:"
  echo "     SKIP_SSE=1 bash tests/smoke_http.sh"
  echo "  2) Increase httplib thread count / run SSE in detached thread pool (server-side fix)."

  return 1
}

# =======================
# Tests
# =======================
test_health() {
  log "Health check: $HEALTH_URL"
  local body
  body="$(curl_get "$HEALTH_URL" || true)"
  assert_contains "$body" '"status"' "GET /health returns JSON with status"
  assert_contains "$body" '"ok"' "GET /health status is ok"
}

test_info_endpoints() {
  log "Server info: $INFO_URL"
  local body
  body="$(curl_get "$INFO_URL" || true)"
  assert_contains "$body" '"endpoints"' "GET / returns endpoints list"
  assert_contains "$body" "\"path\": \"${JSONRPC_PATH}\"" "GET / includes JSON-RPC endpoint path"
}

test_initialize() {
  log "JSON-RPC initialize: $JSONRPC_URL"
  local resp
  resp="$(curl_json "$JSONRPC_URL" '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}' || true)"
  assert_jq "$resp" '.jsonrpc=="2.0" and .id==1 and (.result!=null) and (.error==null)' "initialize returns result (no error)"
}

test_tools_list() {
  log "JSON-RPC tools/list"
  local resp
  resp="$(curl_json "$JSONRPC_URL" '{"jsonrpc":"2.0","id":2,"method":"tools/list","params":{}}' || true)"
  assert_jq "$resp" '.id==2 and (.result.tools|type)=="array"' "tools/list returns tools array"
  assert_jq "$resp" '.result.tools | map(.name) | index("echo") != null' "tools/list contains echo"
  assert_jq "$resp" '.result.tools | map(.name) | index("calculate") != null' "tools/list contains calculate"
  assert_jq "$resp" '.result.tools | map(.name) | index("get_time") != null' "tools/list contains get_time"
  assert_jq "$resp" '.result.tools | map(.name) | index("get_weather") != null' "tools/list contains get_weather"
  assert_jq "$resp" '.result.tools | map(.name) | index("write_file") != null' "tools/list contains write_file"
}

test_tool_echo() {
  log "JSON-RPC tools/call echo"
  local resp
  resp="$(curl_json "$JSONRPC_URL" '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"echo","arguments":{"message":"hello"}}}' || true)"
  assert_jq "$resp" '.id==3 and (.result.content|type)=="array"' "echo returns content array"
  assert_jq "$resp" '.result.content[0].type=="text"' "echo content[0].type is text"
  assert_jq "$resp" '.result.content[0].text | contains("Echo: hello")' "echo returns expected text"
}

test_tool_calculate_div0() {
  log "JSON-RPC tools/call calculate (divide by zero)"
  local resp
  resp="$(curl_json "$JSONRPC_URL" '{"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"calculate","arguments":{"operation":"divide","a":10,"b":0}}}' || true)"
  assert_jq "$resp" '.id==5 and ((.result.isError==true) or (.result.is_error==true))' "divide by zero sets isError=true"
  assert_jq "$resp" '.result.content[0].text | contains("Division by zero")' "divide by zero returns correct message"
}

test_sse_events() {
  log "SSE events stream: $SSE_EVENTS_URL (read ${SSE_EVENTS_LISTEN_S}s)"
  local out
  out="$("$CURL_BIN" -sS -N --max-time "$SSE_EVENTS_LISTEN_S" "$SSE_EVENTS_URL" 2>/dev/null || true)"
  assert_contains "$out" '"type":"connected"' "SSE /sse/events sends connected"
  assert_contains "$out" '"type":"server_status"' "SSE /sse/events sends server_status"
}

test_sse_tool_calls() {
  log "SSE tool_calls: $SSE_TOOLCALLS_URL (wait connected -> trigger -> wait events)"

  local out_file="${TMP_DIR}/mcp_sse_tool_calls_$$.log"
  rm -f "$out_file" >/dev/null 2>&1 || true

  "$CURL_BIN" -sS -N --max-time "$SSE_TOOLCALLS_LISTEN_S" "$SSE_TOOLCALLS_URL" \
    > "$out_file" 2>/dev/null &
  local sse_pid=$!

  # wait connected (up to ~2s)
  local connected_ok=0
  for _ in {1..20}; do
    if grep -q '"type":"connected"' "$out_file" 2>/dev/null; then
      connected_ok=1
      break
    fi
    sleep 0.1
  done

  if [[ "$connected_ok" -ne 1 ]]; then
    kill "$sse_pid" >/dev/null 2>&1 || true
    wait "$sse_pid" >/dev/null 2>&1 || true
    local out=""
    out="$(cat "$out_file" 2>/dev/null || true)"
    rm -f "$out_file" >/dev/null 2>&1 || true
    echo "$out" | head -n 50
    bad "SSE /sse/tool_calls did not emit connected in time"
    return 1
  fi
  ok "SSE /sse/tool_calls sends connected"

  # trigger tool call
  curl_json "$JSONRPC_URL" \
    '{"jsonrpc":"2.0","id":12,"method":"tools/call","params":{"name":"echo","arguments":{"message":"trigger sse"}}}' \
    >/dev/null || true

  # wait for events (up to ~3s)
  local start_ok=0
  local end_ok=0
  for _ in {1..30}; do
    grep -q '"type":"tool_call_start"' "$out_file" 2>/dev/null && start_ok=1
    grep -q '"type":"tool_call_end"' "$out_file" 2>/dev/null && end_ok=1
    if [[ "$start_ok" -eq 1 && "$end_ok" -eq 1 ]]; then
      break
    fi
    sleep 0.1
  done

  wait "$sse_pid" >/dev/null 2>&1 || true

  local out=""
  out="$(cat "$out_file" 2>/dev/null || true)"
  rm -f "$out_file" >/dev/null 2>&1 || true

  if [[ "$start_ok" -eq 1 ]]; then
    ok "SSE /sse/tool_calls sends tool_call_start"
  else
    echo "$out" | tail -n 60
    bad "SSE /sse/tool_calls sends tool_call_start"
    return 1
  fi

  if [[ "$end_ok" -eq 1 ]]; then
    ok "SSE /sse/tool_calls sends tool_call_end"
  else
    echo "$out" | tail -n 60
    bad "SSE /sse/tool_calls sends tool_call_end"
    return 1
  fi
}

# =======================
# Main
# =======================
main() {
  require_bin "$CURL_BIN"
  if ! command -v "$JQ_BIN" >/dev/null 2>&1; then
    log "jq not found; assertions will be weaker. Install via: sudo apt-get update && sudo apt-get install -y jq"
  fi

  log "Base URL: $BASE_URL"
  log "JSON-RPC URL: $JSONRPC_URL"

  wait_server_ready

  test_health
  test_info_endpoints
  test_initialize
  test_tools_list
  test_tool_echo
  test_tool_calculate_div0

  if [[ "$SKIP_SSE" == "1" ]]; then
    log "SKIP_SSE=1 -> skipping SSE tests"
  else
    test_sse_events
    test_sse_tool_calls
  fi

  echo
  echo -e "${YELLOW}==== Summary ====${RESET}"
  echo -e "PASS: ${GREEN}${PASS_CNT}${RESET}"
  echo -e "FAIL: ${RED}${FAIL_CNT}${RESET}"

  if (( FAIL_CNT > 0 )); then
    exit 1
  fi
}

main "$@"