#ifndef REDIS_DATABASE_H
#define REDIS_DATABASE_H

#include <string>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <chrono>
#include <fstream>

using namespace std;

class RedisDatabase {
public: 
    // Get the singleton instance
    static RedisDatabase& getInstance();

    // Common Commands
    bool flushAll();

    // Key/Value Operations
    void set(const string& key, const string& value);
    bool get(const string& key, string& value);
    vector<string> keys();
    string type(const string& key);
    bool del(const string& key);
    bool expire(const string& key, int seconds);
    void purgeExpired(); // Public interface locks mutex
    bool rename(const string& oldKey, const string& newKey);

    // List Operations
    vector<string> lget(const string& key);
    ssize_t llen(const string& key);
    void lpush(const string& key, const string& value);
    void rpush(const string& key, const string& value);
    bool lpop(const string& key, string& value);
    bool rpop(const string& key, string& value);
    int lrem(const string& key, int count, const string& value);
    bool lindex(const string& key, int index, string& value);
    bool lset(const string& key, int index, const string& value);
    vector<string> lrange(const string& key, int start, int stop); // New Command

    // Hash Operations
    bool hset(const string& key, const string& field, const string& value);
    bool hget(const string& key, const string& field, string& value);
    bool hexists(const string& key, const string& field);
    bool hdel(const string& key, const string& field);
    unordered_map<string, string> hgetall(const string& key);
    vector<string> hkeys(const string& key);
    vector<string> hvals(const string& key);
    ssize_t hlen(const string& key);
    bool hmset(const string& key, const vector<pair<string, string>>& fieldValues);

    // Expiration operations
    int ttl(const string& key); // New Command
    bool persist(const string& key); // New Command

    // Persistence
    bool dump(const string& filename);
    bool load(const string& filename);
    
    // AOF support
    void appendToAOF(const vector<string>& tokens);
    bool loadFromAOF(const string& filename);
    void setReplayingAOF(bool replaying);

    // Metrics for Dashboard
    size_t getKeyCount();
    size_t getStringKeyCount();
    size_t getListKeyCount();
    size_t getHashKeyCount();
    size_t getTTLKeyCount();

private:
    RedisDatabase() = default;
    ~RedisDatabase() = default;
    RedisDatabase(const RedisDatabase&) = delete;
    RedisDatabase& operator=(const RedisDatabase&) = delete;

    // Internal lock-free helpers (assumes db_mutex is held)
    bool checkExpired(const string& key);
    void purgeExpiredNoLock();
    void clearOtherTypes(const string& key, const string& activeType);

    recursive_mutex db_mutex;
    unordered_map<string, string> kv_store;
    unordered_map<string, vector<string>> list_store;
    unordered_map<string, unordered_map<string, string>> hash_store;
    unordered_map<string, chrono::steady_clock::time_point> expiry_map;

    // AOF file handling
    mutex aof_mutex;
    ofstream aof_stream;
    bool replaying_aof = false;
};

// URL Encoding/Decoding helpers for safe text persistence
string urlEncode(const string& value);
string urlDecode(const string& value);

#endif