# Redis-Style Command Reference Guide

This guide provides detailed explanations, syntax, examples, and expected responses for all commands supported by this Redis-like C++ server. You can run these commands using the standard client `redis-cli` or any other RESP-compliant client.

---

## 📋 Table of Contents
1. [Common & Utility Commands](#-common--utility-commands)
2. [Key/Value (String) Operations](#-keyvalue-string-operations)
3. [List Operations](#-list-operations)
4. [Hash Operations](#-hash-operations)
5. [Pub/Sub Messaging Operations](#-pubsub-messaging-operations)

---

## 🛠️ Common & Utility Commands

### 1. PING
- **Syntax**: `PING [message]`
- **Description**: Verifies server connection status. If a message is provided, the server returns the message back; otherwise, it returns `PONG`.
- **Examples**:
  ```bash
  127.0.0.1:6379> PING
  PONG
  
  127.0.0.1:6379> PING "Hello Server"
  "Hello Server"
  ```
- **RESP Return**:
  - Without arg: Simple String (`+PONG\r\n`)
  - With arg: Simple String (`+<message>\r\n`)

### 2. ECHO
- **Syntax**: `ECHO <message>`
- **Description**: Returns the exact message sent by the client. Useful for debugging connectivity.
- **Example**:
  ```bash
  127.0.0.1:6379> ECHO "Testing Connection"
  "Testing Connection"
  ```
- **RESP Return**: Simple String (`+<message>\r\n`)

### 3. FLUSHALL
- **Syntax**: `FLUSHALL`
- **Description**: Deletes all keys (Strings, Lists, and Hashes) from the database and clears all active TTL expirations.
- **Example**:
  ```bash
  127.0.0.1:6379> FLUSHALL
  OK
  ```
- **RESP Return**: Simple String (`+OK\r\n`)

---

## 🔑 Key/Value (String) Operations

### 1. SET
- **Syntax**: `SET <key> <value>`
- **Description**: Associates a string value with a key. Overwrites any existing key (regardless of datatype) and removes any active TTL.
- **Example**:
  ```bash
  127.0.0.1:6379> SET username "ata_aksoy"
  OK
  ```
- **RESP Return**: Simple String (`+OK\r\n`)

### 2. GET
- **Syntax**: `GET <key>`
- **Description**: Retrieves the string value stored at `<key>`.
- **Example**:
  ```bash
  127.0.0.1:6379> GET username
  "ata_aksoy"
  ```
- **RESP Return**: 
  - On Success: Bulk String (`$<len>\r\n<value>\r\n`)
  - If Non-existent / Expired: Null Bulk String (`$-1\r\n`)

### 3. KEYS
- **Syntax**: `KEYS *`
- **Description**: Lists all active keys across all datatypes (Strings, Lists, Hashes) present in the database.
- **Example**:
  ```bash
  127.0.0.1:6379> KEYS *
  1) "username"
  ```
- **RESP Return**: Array of Bulk Strings (`*1\r\n$<len>\r\n<key>\r\n`)

### 4. TYPE
- **Syntax**: `TYPE <key>`
- **Description**: Identifies the datatype of the value stored at `<key>`.
- **Example**:
  ```bash
  127.0.0.1:6379> TYPE username
  string
  ```
- **RESP Return**: Simple String representing the type: `+string\r\n`, `+list\r\n`, `+hash\r\n`, or `+none\r\n` (if not found).

### 5. DEL / UNLINK
- **Syntax**: `DEL <key>` or `UNLINK <key>`
- **Description**: Deletes a key from the database along with its expiration timestamp.
- **Example**:
  ```bash
  127.0.0.1:6379> DEL username
  (integer) 1
  ```
- **RESP Return**: Integer representing count of deleted keys: `:1\r\n` (deleted) or `:0\r\n` (key didn't exist).

### 6. EXPIRE
- **Syntax**: `EXPIRE <key> <seconds>`
- **Description**: Configures a time-to-live (TTL) expiration on `<key>`. The key is automatically deleted after the specified seconds.
- **Example**:
  ```bash
  127.0.0.1:6379> EXPIRE session:token 60
  OK
  ```
- **RESP Return**: Simple String (`+OK\r\n`) on success, or Error String if key is not found.

### 7. RENAME
- **Syntax**: `RENAME <old_key> <new_key>`
- **Description**: Renames `<old_key>` to `<new_key>`. Clears any pre-existing TTL on `<new_key>` upon overwrite.
- **Example**:
  ```bash
  127.0.0.1:6379> RENAME session:token auth:token
  OK
  ```
- **RESP Return**: Simple String (`+OK\r\n`) or Error String if old key does not exist.

### 8. TTL
- **Syntax**: `TTL <key>`
- **Description**: Returns the remaining Time-To-Live in seconds of a key with an active expiration.
- **Example**:
  ```bash
  127.0.0.1:6379> TTL auth:token
  (integer) 52
  ```
- **RESP Return**: Integer response:
  - Remaining TTL in seconds (e.g., `:52\r\n`)
  - `-1` if key is persistent (no expire set) (e.g., `:-1\r\n`)
  - `-2` if key does not exist or has expired (e.g., `:-2\r\n`)

### 9. PERSIST
- **Syntax**: `PERSIST <key>`
- **Description**: Removes any active expiration timer on `<key>`, converting it back into a persistent key.
- **Example**:
  ```bash
  127.0.0.1:6379> PERSIST auth:token
  (integer) 1
  ```
- **RESP Return**: Integer response:
  - `:1\r\n` if expiration was successfully removed.
  - `:0\r\n` if key exists but has no expiration, or if key does not exist.

---

## 📦 List Operations

### 1. LPUSH
- **Syntax**: `LPUSH <key> <value1> [value2 ...]`
- **Description**: Prepends one or multiple values to the head of the list at `<key>`. Inserts arguments from left to right.
- **Example**:
  ```bash
  127.0.0.1:6379> LPUSH task_queue "task1" "task2"
  (integer) 2
  ```
- **RESP Return**: Integer representing new list size (e.g., `:2\r\n`).

### 2. RPUSH
- **Syntax**: `RPUSH <key> <value1> [value2 ...]`
- **Description**: Appends one or multiple values to the tail of the list at `<key>`.
- **Example**:
  ```bash
  127.0.0.1:6379> RPUSH task_queue "task3"
  (integer) 3
  ```
- **RESP Return**: Integer representing new list size (e.g., `:3\r\n`).

### 3. LPOP
- **Syntax**: `LPOP <key>`
- **Description**: Removes and returns the first element at the head of the list.
- **Example**:
  ```bash
  127.0.0.1:6379> LPOP task_queue
  "task2"
  ```
- **RESP Return**: Bulk String value popped (e.g., `$5\r\ntask2\r\n`) or Null Bulk String (`$-1\r\n`) if list is empty or non-existent.

### 4. RPOP
- **Syntax**: `RPOP <key>`
- **Description**: Removes and returns the last element at the tail of the list.
- **Example**:
  ```bash
  127.0.0.1:6379> RPOP task_queue
  "task3"
  ```
- **RESP Return**: Bulk String value popped or Null Bulk String (`$-1\r\n`) if empty.

### 5. LGET
- **Syntax**: `LGET <key>`
- **Description**: Custom command retrieving all elements currently stored in the list.
- **Example**:
  ```bash
  127.0.0.1:6379> LGET task_queue
  1) "task1"
  ```
- **RESP Return**: RESP Array of Bulk Strings.

### 6. LLEN
- **Syntax**: `LLEN <key>`
- **Description**: Returns the number of elements in the list.
- **Example**:
  ```bash
  127.0.0.1:6379> LLEN task_queue
  (integer) 1
  ```
- **RESP Return**: Integer representing length (e.g., `:1\r\n`).

### 7. LINDEX
- **Syntax**: `LINDEX <key> <index>`
- **Description**: Retrieves the list element at the specific index. Offset index can be negative (e.g., `-1` representing the last element, `-2` the second to last).
- **Example**:
  ```bash
  127.0.0.1:6379> LINDEX task_queue 0
  "task1"
  ```
- **RESP Return**: Bulk String value or Null Bulk String (`$-1\r\n`) if index is out of bounds.

### 8. LSET
- **Syntax**: `LSET <key> <index> <value>`
- **Description**: Modifies the value of an existing element in the list at a specific index. Index can be negative.
- **Example**:
  ```bash
  127.0.0.1:6379> LSET task_queue 0 "task_updated"
  OK
  ```
- **RESP Return**: Simple String (`+OK\r\n`) or Error String if index is out of bounds or list does not exist.

### 9. LRANGE
- **Syntax**: `LRANGE <key> <start> <stop>`
- **Description**: Returns a specified sub-range of elements in the list (inclusive of both `start` and `stop` indices). Supports negative index offsets.
- **Example**:
  ```bash
  127.0.0.1:6379> RPUSH colors "red" "green" "blue" "yellow"
  (integer) 4
  127.0.0.1:6379> LRANGE colors 1 2
  1) "green"
  2) "blue"
  ```
- **RESP Return**: RESP Array of Bulk Strings.

### 10. LREM
- **Syntax**: `LREM <key> <count> <value>`
- **Description**: Removes occurrences of `<value>` from the list.
  - `count > 0`: Removes occurrences matching value from head to tail.
  - `count < 0`: Removes occurrences matching value from tail to head.
  - `count = 0`: Removes all occurrences matching value.
- **Example**:
  ```bash
  127.0.0.1:6379> LREM colors 0 "green"
  (integer) 1
  ```
- **RESP Return**: Integer count of elements removed.

---

## 🗂️ Hash Operations

### 1. HSET
- **Syntax**: `HSET <key> <field> <value> [<field2> <value2> ...]`
- **Description**: Sets the specified fields in the hash stored at `<key>` to their respective values. Supports setting multiple field-value pairs in a single command.
- **Example**:
  ```bash
  127.0.0.1:6379> HSET user:100 name "Alice" age "30"
  (integer) 2
  ```
- **RESP Return**: Integer representing the count of **new fields** created (fields that did not pre-exist in the hash) (e.g., `:2\r\n`).

### 2. HMSET
- **Syntax**: `HMSET <key> <field> <value> [<field2> <value2> ...]`
- **Description**: Sets multiple fields in the hash at `<key>` to their respective values.
- **Example**:
  ```bash
  127.0.0.1:6379> HMSET user:100 city "Berlin" role "admin"
  OK
  ```
- **RESP Return**: Simple String (`+OK\r\n`).

### 3. HGET
- **Syntax**: `HGET <key> <field>`
- **Description**: Returns the value associated with `<field>` in the hash.
- **Example**:
  ```bash
  127.0.0.1:6379> HGET user:100 name
  "Alice"
  ```
- **RESP Return**: Bulk String value, or Null Bulk String (`$-1\r\n`) if hash/field is missing.

### 4. HEXISTS
- **Syntax**: `HEXISTS <key> <field>`
- **Description**: Verifies if `<field>` exists in the hash stored at `<key>`.
- **Example**:
  ```bash
  127.0.0.1:6379> HEXISTS user:100 age
  (integer) 1
  ```
- **RESP Return**: Integer `:1\r\n` (exists) or `:0\r\n` (does not exist).

### 5. HDEL
- **Syntax**: `HDEL <key> <field>`
- **Description**: Deletes `<field>` from the hash.
- **Example**:
  ```bash
  127.0.0.1:6379> HDEL user:100 role
  (integer) 1
  ```
- **RESP Return**: Integer `:1\r\n` (field deleted) or `:0\r\n` (field was not present).

### 6. HLEN
- **Syntax**: `HLEN <key>`
- **Description**: Returns the total number of fields contained in the hash.
- **Example**:
  ```bash
  127.0.0.1:6379> HLEN user:100
  (integer) 3
  ```
- **RESP Return**: Integer count of fields (e.g., `:3\r\n`).

### 7. HKEYS
- **Syntax**: `HKEYS <key>`
- **Description**: Retrieves a list containing all field names inside the hash.
- **Example**:
  ```bash
  127.0.0.1:6379> HKEYS user:100
  1) "name"
  2) "age"
  3) "city"
  ```
- **RESP Return**: RESP Array of Bulk Strings.

### 8. HVALS
- **Syntax**: `HVALS <key>`
- **Description**: Retrieves a list containing all field values inside the hash.
- **Example**:
  ```bash
  127.0.0.1:6379> HVALS user:100
  1) "Alice"
  2) "30"
  3) "Berlin"
  ```
- **RESP Return**: RESP Array of Bulk Strings.

### 9. HGETALL
- **Syntax**: `HGETALL <key>`
- **Description**: Retrieves all fields and their values from the hash.
- **Example**:
  ```bash
  127.0.0.1:6379> HGETALL user:100
  1) "name"
  2) "Alice"
  3) "age"
  4) "30"
  5) "city"
  6) "Berlin"
  ```
- **RESP Return**: RESP Array of Bulk Strings where every odd element is a field name and every even element is its value.

---

## 📣 Pub/Sub Messaging Operations

### 1. SUBSCRIBE
- **Syntax**: `SUBSCRIBE <channel> [channel2 ...]`
- **Description**: Subscribes the client connection to one or more pub/sub channels. Once subscribed, the client connection enters subscription mode and will only accept subscription management commands (`SUBSCRIBE`, `UNSUBSCRIBE`, `PING`, or `QUIT`). Real-time messages published to these channels will be pushed to the client connection stream automatically.
- **Example**:
  ```bash
  127.0.0.1:6379> SUBSCRIBE news chat
  Reading messages... (press Ctrl-C to quit)
  1) "subscribe"
  2) "news"
  3) (integer) 1
  1) "subscribe"
  2) "chat"
  3) (integer) 2
  ```
- **RESP Return**: For each channel, a 3-element RESP Array:
  1. `"subscribe"` (Bulk String)
  2. Channel name (Bulk String)
  3. Total active subscriptions for this client (Integer)

### 2. PUBLISH
- **Syntax**: `PUBLISH <channel> <message>`
- **Description**: Sends a text message to all active client connections currently subscribed to `<channel>`.
- **Example**:
  ```bash
  127.0.0.1:6379> PUBLISH news "Breaking News: C++ Server Updated!"
  (integer) 1
  ```
- **RESP Return**: Integer representing the count of subscriber sockets that received the message (e.g., `:1\r\n`).

### 3. UNSUBSCRIBE
- **Syntax**: `UNSUBSCRIBE [channel1 channel2 ...]`
- **Description**: Unsubscribes the client connection from specified channels. If no channels are provided, the client is unsubscribed from all currently subscribed channels, restoring the connection to normal command mode.
- **Example**:
  ```bash
  127.0.0.1:6379> UNSUBSCRIBE news
  1) "unsubscribe"
  2) "news"
  3) (integer) 1
  ```
- **RESP Return**: For each channel, a 3-element RESP Array:
  1. `"unsubscribe"` (Bulk String)
  2. Channel name (Bulk String)
  3. Remaining active subscriptions for this client (Integer)
