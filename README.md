# Redis-Style In-Memory C++ Server

A high-performance, robust, multithreaded Redis-compatible in-memory data store written in C++. It supports strings, lists, and hashes, full RESP protocol parsing (with pipeline/partial read handling), multi-client concurrency, Pub/Sub messaging, AOF logging, and a beautiful terminal-based GUI dashboard.

For a detailed explanation of the system architecture, flow diagrams, and a comprehensive list of supported commands, please refer to [documentation.md](documentation.md).

---

## ✨ Features & Enhancements

- **Modern C++ Architecture**: Built using clean, thread-safe C++17 paradigms.
- **Robust RESP Parser**: Custom stateful RESP parser that handles TCP stream fragmentation (partial reads) and pipelined commands.
- **Lazy Expiration (O(1))**: Replaced expensive scans of TTL keys with O(1) lazy eviction on key access.
- **Type Safety & Integrity**: Guarantees key type consistency across stores. If a key is overwritten with a different type, previous values in other stores are cleaned up.
- **Pub/Sub Subsystem**: Fully implemented `SUBSCRIBE`, `UNSUBSCRIBE`, and `PUBLISH` messaging patterns with a thread-safe registry.
- **Dual-Layer Persistence**:
  - **AOF Logging (`appendonly.aof`)**: Successful database mutations are synchronously written as raw RESP commands and replayed on startup.
  - **RDB Backups (`dump.my_rdb`)**: Periodically dumps database memory states. Space and colon characters are percent-encoded to prevent data corruption.
- **Terminal GUI Dashboard**: Real-time server stats (uptime, connections, keys by data type, commands run) and command log updates printed to TTY. Fallbacks to standard line logs if output is piped or redirected.

---

## 🛠️ Build and Run Instructions

Runs natively on Windows (no WSL/MSYS2 shell required at runtime — just a **mingw-w64** `g++`), as well as Linux, macOS, and WSL. See [RUNNING.md](RUNNING.md) for a full step-by-step guide, or [documentation.md](documentation.md) for details.

### Build with `make`
```bash
make rebuild
```
Detects the OS automatically: produces `my_redis_server.exe` (linked with `ws2_32`) on Windows, `my_redis_server` on POSIX.

### Manual Compilation
```powershell
# Windows (mingw-w64)
g++ -std=c++17 -Wall -pthread -Iinclude src/*.cpp -o my_redis_server.exe -lws2_32
```
```bash
# Linux/macOS/WSL
g++ -std=c++17 -Wall -pthread -Iinclude src/*.cpp -o my_redis_server
```

### Build in VS Code
Press `Ctrl+Shift+B` to build (`.vscode/tasks.json`), or `F5` to build and debug.

### Running the Server

**Windows (VS Code, recommended):** `Ctrl+Shift+P` → "Tasks: Run Task" → **"run redis server"** (builds first, then runs in its own terminal panel with the live dashboard). Or press `F5` to build+run under the debugger.

**Windows (PowerShell manually):**
```powershell
.\my_redis_server.exe          # default port 6379
.\my_redis_server.exe 6380     # custom port
```
```bash
# Linux/macOS/WSL
./my_redis_server
./my_redis_server 6380
```

### Connecting and Running Commands (Windows/PowerShell)

With the server running in one terminal, open a **second** PowerShell tab and use the bundled [redis-client.ps1](redis-client.ps1) — no `redis-cli`/telnet install required:

```powershell
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass -Force
.\redis-client.ps1
```

This gives a `redis>` prompt where you can type commands directly:
```
PING
SET name Claude
GET name
RPUSH mylist a b c
LRANGE mylist 0 -1
KEYS *
```
Type `quit` to disconnect. See [RUNNING.md](RUNNING.md) for the full walkthrough (compiler setup, build options, troubleshooting).

---

## 🧪 Testing

We provide two test suites:
1. **`test_all.sh`**: Validates the base command set (Strings, Lists, Hashes).
2. **`test_extended.sh`**: Validates new features (spaces in keys, TTL, PERSIST, LRANGE, and Lazy Expiration).

These are bash scripts, so on Windows they need Git Bash (bundled with Git for Windows) or WSL to run — only the test scripts have this requirement, the server itself does not. To run all tests:
```bash
# Start server in background
./my_redis_server 6379 > server.log 2>&1 &
sleep 2

# Make scripts executable
chmod +x test_all.sh test_extended.sh

# Run tests
./test_all.sh
./test_extended.sh

# Kill server gracefully (initiates RDB dump)
kill %1
```

---

## 📁 Repository Structure

```
├── include/                 # Header declarations
│   ├── Logger.h             # Thread-safe logging
│   ├── PubSubManager.h      # Pub/Sub registry and dispatching
│   ├── RedisCommandHandler.h# Connection-bound RESP command processor
│   ├── RedisDatabase.h      # Synchronized in-memory stores and persistence
│   └── RedisServer.h        # Multithreaded TCP socket server
├── src/                     # C++ source code
│   ├── Logger.cpp
│   ├── PubSubManager.cpp
│   ├── RedisCommandHandler.cpp
│   ├── RedisDatabase.cpp
│   ├── RedisServer.cpp
│   └── main.cpp             # Entry point (CLI & Dashboard GUI Loop)
├── Concepts,UseCases&Tests.md
├── documentation.md         # Full design diagrams and command references
├── Makefile                 # Cross-platform (Windows/Linux/macOS/WSL) compilation rules
├── README.md                # Project landing page
├── RUNNING.md               # Step-by-step build/run guide
├── redis-client.ps1         # PowerShell TCP client for running commands without redis-cli/telnet
├── test_all.sh              # Base testing script
└── test_extended.sh         # Extended testing script
```
