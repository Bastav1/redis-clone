# Redis-Style C++ Server Documentation

This document explains the architecture, design flow, and instructions for building and running the Redis-like C++ server.

---

## ⚡ Architecture Flow Diagram

Below is the Mermaid.js flow diagram illustrating the request/response lifecycle, threading model, data access layers, and persistence mechanisms.

```mermaid
graph TD
    %% Main Thread & Initialization
    subgraph Initialization ["Main Execution (main.cpp)"]
        Start([Start Server]) --> CheckAOF{AOF File Exist?}
        CheckAOF -- Yes --> ReplayAOF[Replay appendonly.aof]
        CheckAOF -- No --> CheckRDB{RDB File Exist?}
        CheckRDB -- Yes --> LoadRDB[Load dump.my_rdb]
        CheckRDB -- No --> EmptyDB[Initialize Empty DB]
        
        ReplayAOF --> InitServer[Instantiate RedisServer]
        LoadRDB --> InitServer
        EmptyDB --> InitServer
        
        InitServer --> InitSockets["Init Socket Layer (WSAStartup on Windows / no-op on POSIX)"]
        InitSockets --> SpawnTCP[Spawn TCP Accept Thread]
        InitServer --> SpawnRDB[Spawn Periodic Backup Thread]
        InitServer --> RunDashboard[Run Dashboard GUI / Log Loop]
    end

    %% Background Threads
    subgraph BackgroundThreads ["Background Threads"]
        SpawnRDB --> RDBThread[Auto-Persist RDB every 300s]
        RDBThread --> DumpRDB[Dump DB to dump.my_rdb]
        
        SpawnTCP --> TCPLoop{Server Running?}
        TCPLoop -- Yes --> AcceptConn[Accept client connection]
        AcceptConn --> IncConn[Increment Active Connections]
        IncConn --> SpawnClientThread[Spawn Detached Client Thread]
        SpawnClientThread --> TCPLoop
        TCPLoop -- No --> StopTCP[Stop TCP Listening]
    end

    %% Client Connection Thread Lifecycle
    subgraph ClientThread ["Detached Client Thread Lifecycle"]
        SpawnClientThread --> ReadSocket[Read Socket into Connection Buffer]
        ReadSocket --> StreamParse{Parse complete RESP Command?}
        StreamParse -- No --> ReadSocket
        StreamParse -- Yes --> IncCmd[Increment Commands Processed]
        
        IncCmd --> RouteCmd{Route Command}
        
        %% Command Routing & Mutation
        RouteCmd -- Read-Only / Config --> ProcessRead[Execute command on DB]
        RouteCmd -- Pub/Sub Command --> RoutePubSub[Delegate to PubSubManager]
        RouteCmd -- Mutating Command --> ProcessWrite[Execute command on DB]
        
        ProcessWrite --> CheckSuccess{Mutation Succeeded?}
        CheckSuccess -- Yes --> LogAOF[Write raw command to appendonly.aof]
        CheckSuccess -- No --> SendResp
        LogAOF --> SendResp
        
        RoutePubSub --> SendResp
        ProcessRead --> SendResp
        
        SendResp[Send RESP response to Client] --> ConsumeBuf[Consume read bytes from buffer]
        ConsumeBuf --> ReadSocket
        
        %% Disconnect
        ReadSocket -- Socket closed / error --> UnsubAll[Unsubscribe from all Pub/Sub channels]
        UnsubAll --> CloseSocket["Close Socket (closesocket on Windows / close on POSIX)"]
        CloseSocket --> DecConn[Decrement Active Connections]
        DecConn --> EndClient([Client Thread End])
    end

    %% Shared Databases & Synchronization
    subgraph DataStorage ["Memory & Lock Synchronization"]
        ProcessRead -.-> Lock[Acquire db_mutex]
        ProcessWrite -.-> Lock
        Lock -.-> DBStores[(RedisDatabase Single Instance)]
        DBStores -.-> kv[kv_store String]
        DBStores -.-> lst[list_store List]
        DBStores -.-> hsh[hash_store Hash]
        DBStores -.-> exp[expiry_map TTLs]
    end

    %% Pub/Sub Architecture
    subgraph PubSub ["Pub/Sub Routing Engine"]
        RoutePubSub -.-> PSLock[Acquire ps_mutex]
        PSLock -.-> PSMgr[PubSubManager Single Instance]
        PSMgr -.-> ChannelSubs[(channel_subscribers)]
        PSMgr -.-> ClientSubs[(client_subscriptions)]
        PSMgr -.-> SendSub[Direct Send message to Subscriber socket]
    end
```

---

## 🛠️ Prerequisites & Build Instructions

### Prerequisites
To build and run this server, you need:
- A C++17 (or C++20) compliant compiler with Win32-threading support on Windows — a **mingw-w64** `g++` (8.0+), not the older MinGW.org distribution, which lacks `std::thread`/`std::mutex` support. On Linux/macOS, any `g++` 8.0+ or `clang++` 7.0+ works.
- Standard development libraries (`pthread`).

The socket layer is platform-conditional (`winsock2.h`/`ws2tcpip.h` + `ws2_32.lib` on Windows, `sys/socket.h`/`unistd.h`/`netinet/in.h` on POSIX), so the server builds and runs natively on Windows, Linux, macOS, or WSL — no Unix-like environment is required.

### Build Steps

#### Using `make` (Windows via `mingw32-make`, or Unix/WSL via `make`):
Run the following command from the project root to compile the executable:
```bash
make rebuild
```
The Makefile detects the OS and produces `my_redis_server.exe` (linking `ws2_32`) on Windows or `my_redis_server` on POSIX.

#### Manual Compilation:
If you do not have `make` installed, compile using `g++` directly.

Windows (mingw-w64):
```powershell
g++ -std=c++17 -Wall -pthread -Iinclude src/*.cpp -o my_redis_server.exe -lws2_32
```

Linux/macOS/WSL:
```bash
g++ -std=c++17 -Wall -pthread -Iinclude src/*.cpp -o my_redis_server
```

#### Using VS Code directly:
The repo includes `.vscode/tasks.json` and `.vscode/launch.json`. Press `Ctrl+Shift+B` to build, or `F5` to build and debug with GDB — no terminal commands needed.

---

## 🚀 How to Run and Interact

### 1. Launch the Server
Start the server specifying a port number (default is 6379):
```powershell
# Windows (PowerShell/cmd)
.\my_redis_server.exe 6379
```
```bash
# Linux/macOS/WSL
./my_redis_server 6379
```

- **Interactive Dashboard (TTY)**: If launched inside an interactive terminal, a real-time console dashboard will render automatically, showing:
  - Server port, uptime, active connections, and total command executions.
  - Metrics detailing the count of String keys, List keys, Hash keys, and keys monitored with a TTL.
  - A real-time rolling log of the last 6 operations.
- **Background/Logging Mode**: If output is piped or redirected, the dashboard is disabled and stdout receives simple, structured log lines.

### 2. Connect with Client
You can use the standard `redis-cli` or any standard RESP client:
```bash
redis-cli -p 6379
```

---

## 📖 Supported Commands Reference

### Common Commands
- **`PING [message]`**: Returns `PONG` or the optional message.
- **`ECHO <message>`**: Returns the input message.
- **`FLUSHALL`**: Deletes all keys from all databases and clears active expirations.

### Key/Value (String) Operations
- **`SET <key> <value>`**: Sets a string value. Overwrites any existing key and clears its TTL.
- **`GET <key>`**: Retrieves the string value. Returns `(nil)` if not present or expired.
- **`KEYS *`**: Returns a list of all existing keys.
- **`TYPE <key>`**: Returns the type of value stored (`string`, `list`, `hash`, or `none`).
- **`DEL <key>`** / **`UNLINK <key>`**: Deletes the key and its expiration. Returns `1` if deleted, `0` if not.
- **`RENAME <old> <new>`**: Renames a key. Clears any pre-existing TTL on the destination.
- **`EXPIRE <key> <seconds>`**: Sets a relative timeout on a key.
- **`TTL <key>`**: Returns remaining Time-To-Live in seconds (`-1` if persistent, `-2` if not found).
- **`PERSIST <key>`**: Removes the key's expiration, making it persistent.

### List Operations
- **`LPUSH <key> <val1> [val2 ...]`**: Prepends values to a list.
- **`RPUSH <key> <val1> [val2 ...]`**: Appends values to a list.
- **`LPOP <key>`**: Pops and returns the first element of a list.
- **`RPOP <key>`**: Pops and returns the last element of a list.
- **`LGET <key>`**: Returns all elements in the list.
- **`LLEN <key>`**: Returns the list length.
- **`LINDEX <key> <index>`**: Returns the element at index (offsets can be negative).
- **`LSET <key> <index> <value>`**: Sets the value of an element at index.
- **`LRANGE <key> <start> <stop>`**: Returns a range of elements (inclusive, supports negative offsets).
- **`LREM <key> <count> <value>`**: Removes occurrences of value (`count > 0` head-to-tail, `count < 0` tail-to-head, `count = 0` all).

### Hash Operations
- **`HSET <key> <field> <value> [<field> <value> ...]`**: Sets hash fields. Supports multi-field writes.
- **`HMSET <key> <field> <value> [<field> <value> ...]`**: Sets multiple fields.
- **`HGET <key> <field>`**: Gets the value of a field.
- **`HEXISTS <key> <field>`**: Returns `1` if field exists, `0` otherwise.
- **`HDEL <key> <field>`**: Deletes a field. Returns `1` if deleted, `0` otherwise.
- **`HLEN <key>`**: Returns the number of fields in the hash.
- **`HKEYS <key>`**: Returns all field names.
- **`HVALS <key>`**: Returns all field values.
- **`HGETALL <key>`**: Returns all field-value pairs.

### Pub/Sub Operations
- **`SUBSCRIBE <channel> [channel ...]`**: Subscribes to channels. Connection enters subscription mode.
- **`UNSUBSCRIBE [channel ...]`**: Unsubscribes from channels.
- **`PUBLISH <channel> <message>`**: Publishes a message. Returns the count of active subscribers.

---

## 💾 Persistence Specifications

1. **RDB Persistence (`dump.my_rdb`)**:
   - Persists all stores (KV, list, hash, TTL) in a text-based, space-separated format.
   - Keys, values, and list/hash items are **percent-encoded (URL-encoded)** to prevent whitespace or colons from corrupting files upon reload.
   - Automatically executed every 300 seconds (5 minutes) and upon graceful SIGINT/SIGTERM shutdown.
2. **AOF Persistence (`appendonly.aof`)**:
   - Every successful mutating command is immediately appended to `appendonly.aof` in raw RESP array format.
   - Replayed line-by-line during start-up to fully recreate database memory states.
