# TheX

An engineering platform with an AI agent, hardware monitoring, simulation and MCP tools.
Microkernel-style design: independent services that talk only through messages.

## Architecture

```
MCP client (AI agent)
        |  JSON-RPC over stdio
   thex_mcp_server  ->  McpServer
        |
     Gateway  (blocking call -> Request message, matched by correlation_id)
        |
      Router  (one MessageQueue per service, delivery by recipient id)
     /      \
HardwareMonitor   Simulation
(reads /proc)     (cache simulator)
```

| Layer | Where | What |
|---|---|---|
| IPC | `include/thex/ipc`, `src/ipc` | `Message`, `MessageQueue` (blocking, bounded), `Router` |
| Core | `include/thex/core`, `src/core` | `Service` base class (one worker thread), `Gateway`, wire protocol |
| Hardware | `include/thex/hardware` | `/proc` parsers and `HardwareMonitorService` |
| Simulation | `include/thex/simulation` | set-associative LRU `CacheSimulator` and `SimulationService` |
| MCP | `include/thex/mcp`, `apps/thex_mcp` | tool catalog, `McpServer`, `thex_mcp_server` executable |

## Wire protocol between Gateway and services

```
request : {"tool": "<name>", "args": { ... }}
success : {"ok": true,  "result": { ... }}
failure : {"ok": false, "error": {"code": "<code>", "message": "<text>"}}
```

## Tools

| Tool | Service | Arguments |
|---|---|---|
| `get_device_status` | hardware monitor | none |
| `analyze_memory` | hardware monitor | `top` (1-20) |
| `simulate_cache` | simulation | `pattern`, `accesses`, `rows`, `cols`, `element_bytes`, `stride_bytes`, `working_set_kb`, `cache {size_kb, line_bytes, associativity}` |

## Build and test

```
cmake -S . -B cmake-build-debug
cmake --build cmake-build-debug
ctest --test-dir cmake-build-debug --output-on-failure
```

Sanitizers (separate build directories):

```
cmake -S . -B cmake-build-tsan -DTHEX_SANITIZE_THREAD=ON
cmake --build cmake-build-tsan && ctest --test-dir cmake-build-tsan --output-on-failure

cmake -S . -B cmake-build-asan -DTHEX_SANITIZE_ADDRESS=ON
cmake --build cmake-build-asan && ctest --test-dir cmake-build-asan --output-on-failure
```

The first configure downloads nlohmann/json unless it is installed system-wide.

## Connect an AI agent (MCP, stdio)

```
claude mcp add --transport stdio thex -- /absolute/path/to/cmake-build-debug/thex_mcp_server
```

or, for any MCP client, a config entry:

```json
{ "mcpServers": { "thex": { "command": "/absolute/path/to/cmake-build-debug/thex_mcp_server" } } }
```

stdout carries only JSON-RPC messages; logs go to stderr.
