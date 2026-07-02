#include "../include/RedisCommandHandler.h"
#include "../include/RedisDatabase.h"
#include "../include/PubSubManager.h"
#include "../include/Logger.h"

#include <vector>
#include <sstream>
#include <algorithm>
#include <exception>
#include <iostream>

using namespace std;

// Robust RESP parser with partial stream tracking and error tolerance
vector<string> parseRespCommand(const string &input, size_t &bytes_consumed) {
    bytes_consumed = 0;
    vector<string> tokens;
    if (input.empty()) return tokens;

    // Check if it's array format
    if (input[0] != '*') {
        // Inline protocol: read until '\n'
        size_t newline = input.find('\n');
        if (newline == string::npos) {
            return tokens; // Incomplete
        }
        string line = input.substr(0, newline);
        bytes_consumed = newline + 1;
        
        // Remove carriage return if present
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        
        istringstream iss(line);
        string token;
        while (iss >> token) {
            tokens.push_back(token);
        }
        return tokens;
    }

    // RESP Array
    size_t pos = 1; // skip '*'
    size_t crlf = input.find("\r\n", pos);
    if (crlf == string::npos) {
        return tokens; // Incomplete
    }

    int numElements = 0;
    try {
        numElements = stoi(input.substr(pos, crlf - pos));
    } catch (...) {
        bytes_consumed = crlf + 2;
        return tokens; // Malformed element count
    }
    pos = crlf + 2;

    for (int i = 0; i < numElements; i++) {
        if (pos >= input.size()) {
            bytes_consumed = 0; // Reset, mark as incomplete
            return {};
        }
        if (input[pos] != '$') {
            bytes_consumed = pos; // Protocol error
            return tokens;
        }
        pos++; // skip '$'

        crlf = input.find("\r\n", pos);
        if (crlf == string::npos) {
            bytes_consumed = 0;
            return {};
        }

        int len = 0;
        try {
            len = stoi(input.substr(pos, crlf - pos));
        } catch (...) {
            bytes_consumed = crlf + 2;
            return tokens;
        }
        pos = crlf + 2;

        if (len < 0) {
            tokens.push_back("");
            continue;
        }

        if (pos + len + 2 > input.size()) {
            bytes_consumed = 0;
            return {}; // Incomplete: need details + CRLF
        }
        
        if (input.substr(pos + len, 2) != "\r\n") {
            bytes_consumed = pos + len + 2;
            return tokens; // Protocol error
        }

        tokens.push_back(input.substr(pos, len));
        pos += len + 2;
    }

    bytes_consumed = pos;
    return tokens;
}

// Handler implementations
RedisCommandHandler::RedisCommandHandler(int client_socket) : client_socket(client_socket) {}

RedisCommandHandler::~RedisCommandHandler() {
    if (client_socket != -1) {
        vector<string> dummy;
        PubSubManager::getInstance().unsubscribeAll(client_socket, dummy);
    }
}

//----------------------
// Command Handler Helpers
//----------------------
static string handlePing(const vector<string>& tokens, RedisDatabase& /*db*/) {
    if (tokens.size() > 1) {
        return "+" + tokens[1] + "\r\n";
    }
    return "+PONG\r\n";
}

static string handleEcho(const vector<string>& tokens, RedisDatabase& /*db*/) {
    if (tokens.size() < 2)
        return "-Error: ECHO requires a message\r\n";
    return "+" + tokens[1] + "\r\n";
}

static string handleFlushAll(const vector<string>& /*tokens*/, RedisDatabase& db) {
    db.flushAll();
    return "+OK\r\n";
}

static string handleSet(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 3)
        return "-Error: SET requires key and value\r\n";
    db.set(tokens[1], tokens[2]);
    return "+OK\r\n";
}

static string handleGet(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2)
        return "-Error: GET requires key\r\n";
    string value;
    if (db.get(tokens[1], value))
        return "$" + to_string(value.size()) + "\r\n" + value + "\r\n";
    return "$-1\r\n";
}

static string handleKeys(const vector<string>& /*tokens*/, RedisDatabase& db) {
    auto allKeys = db.keys();
    ostringstream oss;
    oss << "*" << allKeys.size() << "\r\n";
    for (const auto& key : allKeys)
        oss << "$" << key.size() << "\r\n" << key << "\r\n";
    return oss.str();
}

static string handleType(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2)
        return "-Error: TYPE requires key\r\n";
    return "+" + db.type(tokens[1]) + "\r\n";
}

static string handleDel(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2)
        return "-Error: DEL requires key\r\n";
    bool res = db.del(tokens[1]);
    return ":" + to_string(res ? 1 : 0) + "\r\n";
}

static string handleExpire(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 3)
        return "-Error: EXPIRE requires key and time in seconds\r\n";
    try {
        int seconds = stoi(tokens[2]);
        if (db.expire(tokens[1], seconds))
            return "+OK\r\n";
        else
            return "-Error: Key not found\r\n";
    } catch (const exception&) {
        return "-Error: Invalid expiration time\r\n";
    }
}

static string handleRename(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 3)
        return "-Error: RENAME requires old key and new key\r\n";
    if (db.rename(tokens[1], tokens[2]))
        return "+OK\r\n";
    return "-Error: Key not found or rename failed\r\n";
}

// List Operations
static string handleLget(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2)
        return "-Error: LGET requires a key\r\n";
    auto elems = db.lget(tokens[1]);
    ostringstream oss;
    oss << "*" << elems.size() << "\r\n";
    for (const auto& e : elems) {
        oss << "$" << e.size() << "\r\n" << e << "\r\n";
    }
    return oss.str();
}

static string handleLlen(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2) 
        return "-Error: LLEN requires key\r\n";
    ssize_t len = db.llen(tokens[1]);
    return ":" + to_string(len) + "\r\n";
}

static string handleLpush(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 3) 
        return "-Error: LPUSH requires key and value\r\n";
    for (size_t i = 2; i < tokens.size(); ++i) {
        db.lpush(tokens[1], tokens[i]);
    }
    ssize_t len = db.llen(tokens[1]);
    return ":" + to_string(len) + "\r\n";
}

static string handleRpush(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 3) 
        return "-Error: RPUSH requires key and value\r\n";
    for (size_t i = 2; i < tokens.size(); ++i) {
        db.rpush(tokens[1], tokens[i]);
    }    
    ssize_t len = db.llen(tokens[1]);
    return ":" + to_string(len) + "\r\n";
}

static string handleLpop(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2) 
        return "-Error: LPOP requires key\r\n";
    string val;
    if (db.lpop(tokens[1], val))
        return "$" + to_string(val.size()) + "\r\n" + val + "\r\n";
    return "$-1\r\n";
}

static string handleRpop(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2) 
        return "-Error: RPOP requires key\r\n";
    string val;
    if (db.rpop(tokens[1], val))
        return "$" + to_string(val.size()) + "\r\n" + val + "\r\n";
    return "$-1\r\n";
}

static string handleLrem(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 4) 
        return "-Error: LREM requires key, count and value\r\n";
    try {
        int count = stoi(tokens[2]);
        int removed = db.lrem(tokens[1], count, tokens[3]);
        return ":" + to_string(removed) + "\r\n";
    } catch (const exception&) {
        return "-Error: Invalid count\r\n";
    }
}

static string handleLindex(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 3) 
        return "-Error: LINDEX requires key and index\r\n";
    try {
        int index = stoi(tokens[2]);
        string value;
        if (db.lindex(tokens[1], index, value)) 
            return "$" + to_string(value.size()) + "\r\n" + value + "\r\n";
        return "$-1\r\n";
    } catch (const exception&) {
        return "-Error: Invalid index\r\n";
    }
}

static string handleLset(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 4) 
        return "-Error: LSET requires key, index and value\r\n";
    try {
        int index = stoi(tokens[2]);
        if (db.lset(tokens[1], index, tokens[3]))
            return "+OK\r\n";
        return "-Error: Index out of range\r\n";
    } catch (const exception&) {
        return "-Error: Invalid index\r\n";
    }
}

static string handleLrange(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 4)
        return "-Error: LRANGE requires key, start and stop\r\n";
    try {
        int start = stoi(tokens[2]);
        int stop = stoi(tokens[3]);
        auto elems = db.lrange(tokens[1], start, stop);
        ostringstream oss;
        oss << "*" << elems.size() << "\r\n";
        for (const auto& e : elems) {
            oss << "$" << e.size() << "\r\n" << e << "\r\n";
        }
        return oss.str();
    } catch (const exception&) {
        return "-Error: Invalid range indices\r\n";
    }
}

// Hash Operations
static string handleHset(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 4 || (tokens.size() % 2) != 0) 
        return "-Error: HSET requires key and at least one field-value pair\r\n";
    int created = 0;
    for (size_t i = 2; i < tokens.size(); i += 2) {
        if (db.hset(tokens[1], tokens[i], tokens[i+1])) {
            created++;
        }
    }
    return ":" + to_string(created) + "\r\n";
}

static string handleHget(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 3) 
        return "-Error: HGET requires key and field\r\n";
    string value;
    if (db.hget(tokens[1], tokens[2], value))
        return "$" + to_string(value.size()) + "\r\n" + value + "\r\n";
    return "$-1\r\n";
}

static string handleHexists(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 3) 
        return "-Error: HEXISTS requires key and field\r\n";
    bool exists = db.hexists(tokens[1], tokens[2]);
    return ":" + to_string(exists ? 1 : 0) + "\r\n";
}

static string handleHdel(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 3) 
        return "-Error: HDEL requires key and field\r\n";
    bool res = db.hdel(tokens[1], tokens[2]);
    return ":" + to_string(res ? 1 : 0) + "\r\n";
}

static string handleHgetall(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2) 
        return "-Error: HGETALL requires key\r\n";
    auto hash = db.hgetall(tokens[1]);
    ostringstream oss;
    oss << "*" << hash.size() * 2 << "\r\n";
    for (const auto& pair: hash) {
        oss << "$" << pair.first.size() << "\r\n" << pair.first << "\r\n";
        oss << "$" << pair.second.size() << "\r\n" << pair.second << "\r\n";
    }
    return oss.str();
}

static string handleHkeys(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2) 
        return "-Error: HKEYS requires key\r\n";
    auto keys = db.hkeys(tokens[1]);
    ostringstream oss;
    oss << "*" << keys.size() << "\r\n";
    for (const auto& key: keys) {
        oss << "$" << key.size() << "\r\n" << key << "\r\n";
    }
    return oss.str();
}

static string handleHvals(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2) 
        return "-Error: HVALS requires key\r\n";
    auto values = db.hvals(tokens[1]);
    ostringstream oss;
    oss << "*" << values.size() << "\r\n";
    for (const auto& val: values) {
        oss << "$" << val.size() << "\r\n" << val << "\r\n";
    }
    return oss.str();
}

static string handleHlen(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2) 
        return "-Error: HLEN requires key\r\n";
    ssize_t len = db.hlen(tokens[1]);
    return ":" + to_string(len) + "\r\n";
}

static string handleHmset(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 4 || (tokens.size() % 2) == 1) 
        return "-Error: HMSET requires key followed by field value pairs\r\n";
    vector<pair<string, string>> fieldValues;
    for (size_t i = 2; i < tokens.size(); i += 2) {
        fieldValues.emplace_back(tokens[i], tokens[i+1]);
    }
    db.hmset(tokens[1], fieldValues);
    return "+OK\r\n";
}

// TTL / Persist Handlers
static string handleTtl(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2)
        return "-Error: TTL requires key\r\n";
    return ":" + to_string(db.ttl(tokens[1])) + "\r\n";
}

static string handlePersist(const vector<string>& tokens, RedisDatabase& db) {
    if (tokens.size() < 2)
        return "-Error: PERSIST requires key\r\n";
    bool res = db.persist(tokens[1]);
    return ":" + to_string(res ? 1 : 0) + "\r\n";
}

// Pub/Sub Handlers
static string handleSubscribe(int client_socket, const vector<string>& tokens) {
    if (tokens.size() < 2)
        return "-Error: SUBSCRIBE requires at least one channel\r\n";
    if (client_socket == -1)
        return "-Error: SUBSCRIBE not allowed here\r\n";

    string total_response;
    for (size_t i = 1; i < tokens.size(); ++i) {
        string channel = tokens[i];
        PubSubManager::getInstance().subscribe(client_socket, channel);
        size_t sub_count = PubSubManager::getInstance().getSubscriptionCount(client_socket);
        
        // *3\r\n$9\r\nsubscribe\r\n$<chan_len>\r\n<channel>\r\n:<sub_count>\r\n
        total_response += "*3\r\n$9\r\nsubscribe\r\n$" + to_string(channel.size()) + "\r\n" + channel + 
                          "\r\n:" + to_string(sub_count) + "\r\n";
    }
    return total_response;
}

static string handleUnsubscribe(int client_socket, const vector<string>& tokens) {
    if (client_socket == -1)
        return "-Error: UNSUBSCRIBE not allowed here\r\n";

    string total_response;
    if (tokens.size() == 1) {
        // Unsubscribe all
        vector<string> unsubbed;
        PubSubManager::getInstance().unsubscribeAll(client_socket, unsubbed);
        if (unsubbed.empty()) {
            total_response = "*3\r\n$11\r\nunsubscribe\r\n$-1\r\n:0\r\n";
        } else {
            size_t remaining = unsubbed.size();
            for (const auto& channel : unsubbed) {
                remaining--;
                total_response += "*3\r\n$11\r\nunsubscribe\r\n$" + to_string(channel.size()) + "\r\n" + channel + 
                                  "\r\n:" + to_string(remaining) + "\r\n";
            }
        }
    } else {
        // Unsubscribe specified channels
        for (size_t i = 1; i < tokens.size(); ++i) {
            string channel = tokens[i];
            PubSubManager::getInstance().unsubscribe(client_socket, channel);
            size_t remaining = PubSubManager::getInstance().getSubscriptionCount(client_socket);
            total_response += "*3\r\n$11\r\nunsubscribe\r\n$" + to_string(channel.size()) + "\r\n" + channel + 
                              "\r\n:" + to_string(remaining) + "\r\n";
        }
    }
    return total_response;
}

static string handlePublish(const vector<string>& tokens) {
    if (tokens.size() < 3)
        return "-Error: PUBLISH requires channel and message\r\n";
    int count = PubSubManager::getInstance().publish(tokens[1], tokens[2]);
    return ":" + to_string(count) + "\r\n";
}


// Main processing router
string RedisCommandHandler::processCommand(const string& commandLine, size_t &bytes_consumed) {
    try {
        auto tokens = parseRespCommand(commandLine, bytes_consumed);
        if (bytes_consumed == 0) return ""; // Incomplete command stream
        if (tokens.empty()) return "-Error: Empty command\r\n";

        string cmd = tokens[0];
        transform(cmd.begin(), cmd.end(), cmd.begin(), ::toupper);
        
        // Log transaction to Logger
        string logMsg = cmd;
        if (tokens.size() > 1) {
            logMsg += " " + tokens[1];
        }
        Logger::getInstance().log(logMsg);

        // Pub/Sub Client validation: If client is subscribed, they can only run SUBSCRIBE, UNSUBSCRIBE, PING, or QUIT
        if (client_socket != -1 && PubSubManager::getInstance().getSubscriptionCount(client_socket) > 0) {
            if (cmd != "SUBSCRIBE" && cmd != "UNSUBSCRIBE" && cmd != "PING" && cmd != "QUIT") {
                return "-ERR only SUBSCRIBE and UNSUBSCRIBE and PING and QUIT are allowed in this state\r\n";
            }
        }

        RedisDatabase& db = RedisDatabase::getInstance();
        string response;

        // Routing table
        if (cmd == "PING")
            response = handlePing(tokens, db);
        else if (cmd == "ECHO")
            response = handleEcho(tokens, db);
        else if (cmd == "FLUSHALL")
            response = handleFlushAll(tokens, db);
        // Key/Value Operations
        else if (cmd == "SET")
            response = handleSet(tokens, db);
        else if (cmd == "GET")
            response = handleGet(tokens, db);
        else if (cmd == "KEYS")
            response = handleKeys(tokens, db);
        else if (cmd == "TYPE")
            response = handleType(tokens, db);
        else if (cmd == "DEL" || cmd == "UNLINK")
            response = handleDel(tokens, db);
        else if (cmd == "EXPIRE")
            response = handleExpire(tokens, db);
        else if (cmd == "RENAME")
            response = handleRename(tokens, db);
        // List Operations
        else if (cmd == "LGET") 
            response = handleLget(tokens, db);
        else if (cmd == "LLEN") 
            response = handleLlen(tokens, db);
        else if (cmd == "LPUSH")
            response = handleLpush(tokens, db);
        else if (cmd == "RPUSH")
            response = handleRpush(tokens, db);
        else if (cmd == "LPOP")
            response = handleLpop(tokens, db);
        else if (cmd == "RPOP")
            response = handleRpop(tokens, db);
        else if (cmd == "LREM")
            response = handleLrem(tokens, db);
        else if (cmd == "LINDEX")
            response = handleLindex(tokens, db);
        else if (cmd == "LSET")
            response = handleLset(tokens, db);
        else if (cmd == "LRANGE")
            response = handleLrange(tokens, db); // New
        // Hash Operations
        else if (cmd == "HSET") 
            response = handleHset(tokens, db);
        else if (cmd == "HGET") 
            response = handleHget(tokens, db);
        else if (cmd == "HEXISTS") 
            response = handleHexists(tokens, db);
        else if (cmd == "HDEL") 
            response = handleHdel(tokens, db);
        else if (cmd == "HGETALL") 
            response = handleHgetall(tokens, db);
        else if (cmd == "HKEYS") 
            response = handleHkeys(tokens, db);
        else if (cmd == "HVALS") 
            response = handleHvals(tokens, db);
        else if (cmd == "HLEN") 
            response = handleHlen(tokens, db);
        else if (cmd == "HMSET") 
            response = handleHmset(tokens, db);
        // TTL/Persist Operations
        else if (cmd == "TTL")
            response = handleTtl(tokens, db); // New
        else if (cmd == "PERSIST")
            response = handlePersist(tokens, db); // New
        // Pub/Sub Operations
        else if (cmd == "SUBSCRIBE")
            response = handleSubscribe(client_socket, tokens); // New
        else if (cmd == "UNSUBSCRIBE")
            response = handleUnsubscribe(client_socket, tokens); // New
        else if (cmd == "PUBLISH")
            response = handlePublish(tokens); // New
        else 
            return "-Error: Unknown command\r\n";

        // Write-Ahead-Logging (AOF) Logging on success:
        // Identify successful mutating commands
        if (response[0] != '-') { // Skip errors
            bool isMutation = false;
            if (cmd == "SET" || cmd == "FLUSHALL" || cmd == "LPUSH" || cmd == "RPUSH" || cmd == "LSET" || cmd == "HMSET") {
                isMutation = true;
            } else if ((cmd == "DEL" || cmd == "UNLINK") && response == ":1\r\n") {
                isMutation = true;
            } else if (cmd == "EXPIRE" && response == "+OK\r\n") {
                isMutation = true;
            } else if (cmd == "RENAME" && response == "+OK\r\n") {
                isMutation = true;
            } else if ((cmd == "LPOP" || cmd == "RPOP") && response != "$-1\r\n") {
                isMutation = true;
            } else if (cmd == "LREM" && response != ":0\r\n" && response[0] == ':') {
                isMutation = true;
            } else if (cmd == "HSET" && response[0] == ':') {
                isMutation = true;
            } else if (cmd == "HDEL" && response == ":1\r\n") {
                isMutation = true;
            }
            
            if (isMutation) {
                db.appendToAOF(tokens);
            }
        }
        return response;

    } catch (const exception& e) {
        return string("-Error: Internal Exception - ") + e.what() + "\r\n";
    } catch (...) {
        return "-Error: Unknown Internal Exception\r\n";
    }
}

// Duplicate execution interface optimized for parsing stored AOF streams (connectionless)
string RedisCommandHandler::processCommandDirect(const vector<string>& tokens) {
    if (tokens.empty()) return "-Error: Empty command\r\n";
    string cmd = tokens[0];
    transform(cmd.begin(), cmd.end(), cmd.begin(), ::toupper);
    RedisDatabase& db = RedisDatabase::getInstance();
    
    try {
        if (cmd == "SET") {
            db.set(tokens[1], tokens[2]);
            return "+OK\r\n";
        } else if (cmd == "FLUSHALL") {
            db.flushAll();
            return "+OK\r\n";
        } else if (cmd == "DEL" || cmd == "UNLINK") {
            db.del(tokens[1]);
            return "+OK\r\n";
        } else if (cmd == "EXPIRE") {
            db.expire(tokens[1], stoi(tokens[2]));
            return "+OK\r\n";
        } else if (cmd == "RENAME") {
            db.rename(tokens[1], tokens[2]);
            return "+OK\r\n";
        } else if (cmd == "LPUSH") {
            for (size_t i = 2; i < tokens.size(); ++i) db.lpush(tokens[1], tokens[i]);
            return "+OK\r\n";
        } else if (cmd == "RPUSH") {
            for (size_t i = 2; i < tokens.size(); ++i) db.rpush(tokens[1], tokens[i]);
            return "+OK\r\n";
        } else if (cmd == "LPOP") {
            string dummy;
            db.lpop(tokens[1], dummy);
            return "+OK\r\n";
        } else if (cmd == "RPOP") {
            string dummy;
            db.rpop(tokens[1], dummy);
            return "+OK\r\n";
        } else if (cmd == "LREM") {
            db.lrem(tokens[1], stoi(tokens[2]), tokens[3]);
            return "+OK\r\n";
        } else if (cmd == "LSET") {
            db.lset(tokens[1], stoi(tokens[2]), tokens[3]);
            return "+OK\r\n";
        } else if (cmd == "HSET") {
            for (size_t i = 2; i < tokens.size(); i += 2) {
                db.hset(tokens[1], tokens[i], tokens[i+1]);
            }
            return "+OK\r\n";
        } else if (cmd == "HDEL") {
            db.hdel(tokens[1], tokens[2]);
            return "+OK\r\n";
        } else if (cmd == "HMSET") {
            vector<pair<string, string>> fieldValues;
            for (size_t i = 2; i < tokens.size(); i += 2) {
                fieldValues.emplace_back(tokens[i], tokens[i+1]);
            }
            db.hmset(tokens[1], fieldValues);
            return "+OK\r\n";
        }
    } catch (...) {
        // Safeguard against corrupted data values replayed from disk logs
    }
    return "-Error: Unknown command in AOF replay\r\n";
}
