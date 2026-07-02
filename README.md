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

### Build with `make` (Unix / WSL)
```bash
make rebuild
```

### Manual Compilation
```bash
g++ -std=c++17 -Wall -pthread -Iinclude src/*.cpp -o my_redis_server
```

### Running the Server
```bash
# Starts server on default port 6379 (launches Terminal Dashboard if run in interactive shell)
./my_redis_server

# Starts server on custom port
./my_redis_server 6380
```

---

## 🧪 Testing

We provide two test suites:
1. **`test_all.sh`**: Validates the base command set (Strings, Lists, Hashes).
2. **`test_extended.sh`**: Validates new features (spaces in keys, TTL, PERSIST, LRANGE, and Lazy Expiration).

To run all tests inside a Unix or WSL bash shell:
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
├── Makefile                 # Linux/WSL compilation rules
├── README.md                # Project landing page
├── test_all.sh              # Base testing script
└── test_extended.sh         # Extended testing script
```
