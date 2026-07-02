#include "../include/RedisDatabase.h"
#include "../include/RedisCommandHandler.h"

#include <fstream>
#include <sstream>
#include <algorithm>
#include <iterator>
#include <mutex>
#include <iomanip>
#include <iostream>

using namespace std;

// URL Encoding/Decoding helpers
string urlEncode(const string& value) {
    ostringstream escaped;
    escaped.fill('0');
    escaped << hex;
    for (char c : value) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            escaped << c;
        } else {
            escaped << '%' << setw(2) << int((unsigned char)c);
        }
    }
    return escaped.str();
}

string urlDecode(const string& value) {
    string result;
    result.reserve(value.size());
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '%' && i + 2 < value.size()) {
            string hexStr = value.substr(i + 1, 2);
            char* end;
            long val = strtol(hexStr.c_str(), &end, 16);
            if (*end == '\0') {
                result += static_cast<char>(val);
                i += 2;
            } else {
                result += '%';
            }
        } else {
            result += value[i];
        }
    }
    return result;
}

// Singleton accessor
RedisDatabase& RedisDatabase::getInstance() {
    static RedisDatabase instance;
    return instance;
}

// Internal Lock-free Helper: check expiration and evict if needed
bool RedisDatabase::checkExpired(const string& key) {
    auto it = expiry_map.find(key);
    if (it != expiry_map.end()) {
        if (chrono::steady_clock::now() > it->second) {
            kv_store.erase(key);
            list_store.erase(key);
            hash_store.erase(key);
            expiry_map.erase(it);
            return true;
        }
    }
    return false;
}

// Internal Lock-free Helper: Purge all expired keys (for keys() and dump())
void RedisDatabase::purgeExpiredNoLock() {
    auto now = chrono::steady_clock::now();
    for (auto it = expiry_map.begin(); it != expiry_map.end(); ) {
        if (now > it->second) {
            kv_store.erase(it->first);
            list_store.erase(it->first);
            hash_store.erase(it->first);
            it = expiry_map.erase(it);
        } else {
            ++it;
        }
    }
}

// Internal Lock-free Helper: Maintain data type consistency
void RedisDatabase::clearOtherTypes(const string& key, const string& activeType) {
    if (activeType != "string") kv_store.erase(key);
    if (activeType != "list") list_store.erase(key);
    if (activeType != "hash") hash_store.erase(key);
}

// Public interface: Purge expired keys
void RedisDatabase::purgeExpired() {
    lock_guard<recursive_mutex> lock(db_mutex);
    purgeExpiredNoLock();
}

// Common Commands
bool RedisDatabase::flushAll() {
    lock_guard<recursive_mutex> lock(db_mutex);
    kv_store.clear();
    list_store.clear();
    hash_store.clear();
    expiry_map.clear();
    return true;
}

// Key/Value Operations
void RedisDatabase::set(const string& key, const string& value) {
    lock_guard<recursive_mutex> lock(db_mutex);
    clearOtherTypes(key, "string");
    expiry_map.erase(key); // SET clears expiration
    kv_store[key] = value;
}

bool RedisDatabase::get(const string& key, string& value) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) {
        return false;
    }
    auto it = kv_store.find(key);
    if (it != kv_store.end()) {
        value = it->second;
        return true;
    }
    return false;
}

vector<string> RedisDatabase::keys() {
    lock_guard<recursive_mutex> lock(db_mutex);
    purgeExpiredNoLock();
    vector<string> result;
    for (const auto& pair : kv_store) {
        result.push_back(pair.first);
    }
    for (const auto& pair : list_store) {
        result.push_back(pair.first);
    }
    for (const auto& pair : hash_store) {
        result.push_back(pair.first);
    }
    return result;
}

string RedisDatabase::type(const string& key) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) {
        return "none";
    }
    if (kv_store.find(key) != kv_store.end()) 
        return "string";
    if (list_store.find(key) != list_store.end())
        return "list";
    if (hash_store.find(key) != hash_store.end()) 
        return "hash";
    return "none";    
}

bool RedisDatabase::del(const string& key) {
    lock_guard<recursive_mutex> lock(db_mutex);
    // Erase TTL
    expiry_map.erase(key);
    
    bool erased = false;
    erased |= kv_store.erase(key) > 0;
    erased |= list_store.erase(key) > 0;
    erased |= hash_store.erase(key) > 0;
    return erased;
}

bool RedisDatabase::expire(const string& key, int seconds) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) {
        return false;
    }
    bool exists = (kv_store.find(key) != kv_store.end()) ||
                  (list_store.find(key) != list_store.end()) ||
                  (hash_store.find(key) != hash_store.end());
    if (!exists)
        return false;
    
    expiry_map[key] = chrono::steady_clock::now() + chrono::seconds(seconds);
    return true;
}

bool RedisDatabase::rename(const string& oldKey, const string& newKey) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(oldKey)) {
        return false;
    }
    checkExpired(newKey); // Erase if newKey was expired
    
    bool found = false;

    // Move string key
    auto itKv = kv_store.find(oldKey);
    if (itKv != kv_store.end()) {
        clearOtherTypes(newKey, "string");
        kv_store[newKey] = itKv->second;
        kv_store.erase(itKv);
        found = true;
    }

    // Move list key
    auto itList = list_store.find(oldKey);
    if (itList != list_store.end()) {
        clearOtherTypes(newKey, "list");
        list_store[newKey] = itList->second;
        list_store.erase(itList);
        found = true;
    }

    // Move hash key
    auto itHash = hash_store.find(oldKey);
    if (itHash != hash_store.end()) {
        clearOtherTypes(newKey, "hash");
        hash_store[newKey] = itHash->second;
        hash_store.erase(itHash);
        found = true;
    }

    // Move expiration
    if (found) {
        auto itExpire = expiry_map.find(oldKey);
        if (itExpire != expiry_map.end()) {
            expiry_map[newKey] = itExpire->second;
            expiry_map.erase(itExpire);
        } else {
            expiry_map.erase(newKey); // Remove destination expiry if source is persistent
        }
    }

    return found;
}

// List Operations
vector<string> RedisDatabase::lget(const string& key) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return {};
    auto it = list_store.find(key);
    if (it != list_store.end()) {
        return it->second; 
    }
    return {}; 
}

ssize_t RedisDatabase::llen(const string& key) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return 0;
    auto it = list_store.find(key);
    if (it != list_store.end()) 
        return it->second.size();
    return 0;
}

void RedisDatabase::lpush(const string& key, const string& value) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) {
        // Was expired, now acts as new key
    }
    clearOtherTypes(key, "list");
    list_store[key].insert(list_store[key].begin(), value);
}

void RedisDatabase::rpush(const string& key, const string& value) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) {
        // Was expired, now acts as new key
    }
    clearOtherTypes(key, "list");
    list_store[key].push_back(value);
}

bool RedisDatabase::lpop(const string& key, string& value) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return false;
    auto it = list_store.find(key);
    if (it != list_store.end() && !it->second.empty()) {
        value = it->second.front();
        it->second.erase(it->second.begin());
        if (it->second.empty()) {
            list_store.erase(it);
            expiry_map.erase(key);
        }
        return true;
    }
    return false;
}

bool RedisDatabase::rpop(const string& key, string& value) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return false;
    auto it = list_store.find(key);
    if (it != list_store.end() && !it->second.empty()) {
        value = it->second.back();
        it->second.pop_back();
        if (it->second.empty()) {
            list_store.erase(it);
            expiry_map.erase(key);
        }
        return true;
    }
    return false;
}

int RedisDatabase::lrem(const string& key, int count, const string& value) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return 0;
    int removed = 0;
    auto it = list_store.find(key);
    if (it == list_store.end()) 
        return 0;

    auto& lst = it->second;

    if (count == 0) {
        auto new_end = remove(lst.begin(), lst.end(), value);
        removed = distance(new_end, lst.end());
        lst.erase(new_end, lst.end());
    } else if (count > 0) {
        for (auto iter = lst.begin(); iter != lst.end() && removed < count; ) {
            if (*iter == value) {
                iter = lst.erase(iter);
                ++removed;
            } else {
                ++iter;
            }
        }
    } else {
        for (auto riter = lst.rbegin(); riter != lst.rend() && removed < (-count); ) {
            if (*riter == value) {
                auto fwdIter = riter.base();
                --fwdIter;
                fwdIter = lst.erase(fwdIter);
                ++removed;
                riter = reverse_iterator<vector<string>::iterator>(fwdIter);
            } else {
                ++riter;
            }
        }
    }
    
    if (lst.empty()) {
        list_store.erase(it);
        expiry_map.erase(key);
    }
    return removed;
}

bool RedisDatabase::lindex(const string& key, int index, string& value) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return false;
    auto it = list_store.find(key);
    if (it == list_store.end()) 
        return false;

    const auto& lst = it->second;
    if (index < 0)
        index = lst.size() + index;
    if (index < 0 || index >= static_cast<int>(lst.size()))
        return false;
    
    value = lst[index];
    return true;
}

bool RedisDatabase::lset(const string& key, int index, const string& value) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return false;
    auto it = list_store.find(key);
    if (it == list_store.end()) 
        return false;

    auto& lst = it->second;
    if (index < 0)
        index = lst.size() + index;
    if (index < 0 || index >= static_cast<int>(lst.size()))
        return false;
    
    lst[index] = value;
    return true;
}

vector<string> RedisDatabase::lrange(const string& key, int start, int stop) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return {};
    auto it = list_store.find(key);
    if (it == list_store.end()) return {};

    const auto& lst = it->second;
    int len = lst.size();
    if (len == 0) return {};

    if (start < 0) start = len + start;
    if (stop < 0) stop = len + stop;

    if (start < 0) start = 0;
    if (stop < 0) stop = 0;
    if (start >= len) return {};
    if (stop >= len) stop = len - 1;
    if (start > stop) return {};

    vector<string> result;
    for (int i = start; i <= stop; ++i) {
        result.push_back(lst[i]);
    }
    return result;
}

// Hash Operations
bool RedisDatabase::hset(const string& key, const string& field, const string& value) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) {
        // Was expired
    }
    clearOtherTypes(key, "hash");
    auto& hash = hash_store[key];
    bool is_new = hash.find(field) == hash.end();
    hash[field] = value;
    return is_new;
}

bool RedisDatabase::hget(const string& key, const string& field, string& value) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return false;
    auto it = hash_store.find(key);
    if (it != hash_store.end()) {
        auto f = it->second.find(field);
        if (f != it->second.end()) {
            value = f->second;
            return true;
        }
    }
    return false;
}

bool RedisDatabase::hexists(const string& key, const string& field) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return false;
    auto it = hash_store.find(key);
    if (it != hash_store.end())
        return it->second.find(field) != it->second.end();
    return false;
}

bool RedisDatabase::hdel(const string& key, const string& field) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return false;
    auto it = hash_store.find(key);
    if (it != hash_store.end()) {
        bool res = it->second.erase(field) > 0;
        if (it->second.empty()) {
            hash_store.erase(it);
            expiry_map.erase(key);
        }
        return res;
    }
    return false;
}

unordered_map<string, string> RedisDatabase::hgetall(const string& key) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return {};
    auto it = hash_store.find(key);
    if (it != hash_store.end())
        return it->second;
    return {};
}

vector<string> RedisDatabase::hkeys(const string& key) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return {};
    vector<string> fields;
    auto it = hash_store.find(key);
    if (it != hash_store.end()) {
        for (const auto& pair: it->second)
            fields.push_back(pair.first);
    }
    return fields;
}

vector<string> RedisDatabase::hvals(const string& key) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return {};
    vector<string> values;
    auto it = hash_store.find(key);
    if (it != hash_store.end()) {
        for (const auto& pair: it->second)
            values.push_back(pair.second);
    }
    return values;
}

ssize_t RedisDatabase::hlen(const string& key) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return 0;
    auto it = hash_store.find(key);
    return (it != hash_store.end()) ? it->second.size() : 0;
}

bool RedisDatabase::hmset(const string& key, const vector<pair<string, string>>& fieldValues) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) {
        // Was expired
    }
    clearOtherTypes(key, "hash");
    for (const auto& pair: fieldValues) {
        hash_store[key][pair.first] = pair.second;
    }
    return true;
}

// TTL / Persist operations
int RedisDatabase::ttl(const string& key) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return -2;

    bool exists = (kv_store.find(key) != kv_store.end()) ||
                  (list_store.find(key) != list_store.end()) ||
                  (hash_store.find(key) != hash_store.end());
    if (!exists) return -2;

    auto it = expiry_map.find(key);
    if (it == expiry_map.end()) return -1;

    auto duration = it->second - chrono::steady_clock::now();
    int seconds = chrono::duration_cast<chrono::seconds>(duration).count();
    return (seconds < 0) ? 0 : seconds;
}

bool RedisDatabase::persist(const string& key) {
    lock_guard<recursive_mutex> lock(db_mutex);
    if (checkExpired(key)) return false;

    auto it = expiry_map.find(key);
    if (it != expiry_map.end()) {
        expiry_map.erase(it);
        return true;
    }
    return false;
}

// RDB text-based dump/load with URL encoding
bool RedisDatabase::dump(const string& filename) {
    lock_guard<recursive_mutex> lock(db_mutex);
    ofstream ofs(filename, ios::binary);
    if (!ofs) return false;

    // Save KV
    for (const auto& kv: kv_store) {
        ofs << "K " << urlEncode(kv.first) << " " << urlEncode(kv.second) << "\n";
    }
    // Save Lists
    for (const auto& kv : list_store) {
        ofs << "L " << urlEncode(kv.first);
        for (const auto& item : kv.second)
            ofs << " " << urlEncode(item);
        ofs << "\n";
    }
    // Save Hashes
    for (const auto& kv : hash_store) {
        ofs << "H " << urlEncode(kv.first);
        for (const auto& field_val : kv.second) 
            ofs << " " << urlEncode(field_val.first) << ":" << urlEncode(field_val.second);
        ofs << "\n";
    }
    
    // Save expirations
    auto now = chrono::steady_clock::now();
    for (const auto& exp : expiry_map) {
        if (exp.second > now) {
            auto remaining = chrono::duration_cast<chrono::seconds>(exp.second - now).count();
            ofs << "E " << urlEncode(exp.first) << " " << remaining << "\n";
        }
    }
    return true;
}

bool RedisDatabase::load(const string& filename) {
    lock_guard<recursive_mutex> lock(db_mutex);
    ifstream ifs(filename, ios::binary);
    if (!ifs) return false;

    kv_store.clear();
    list_store.clear();
    hash_store.clear();
    expiry_map.clear();

    string line;
    while (getline(ifs, line)) {
        if (line.empty()) continue;
        istringstream iss(line);
        char type;
        if (!(iss >> type)) continue;

        if (type == 'K') {
            string key_enc, value_enc;
            if (iss >> key_enc >> value_enc) {
                kv_store[urlDecode(key_enc)] = urlDecode(value_enc);
            }
        } else if (type == 'L') {
            string key_enc;
            if (iss >> key_enc) {
                string item_enc;
                vector<string> list;
                while (iss >> item_enc) {
                    list.push_back(urlDecode(item_enc));
                }
                list_store[urlDecode(key_enc)] = list;
            }
        } else if (type == 'H') {
            string key_enc;
            if (iss >> key_enc) {
                unordered_map<string, string> hash;
                string pair_enc;
                while (iss >> pair_enc) {
                    auto pos = pair_enc.find(':');
                    if (pos != string::npos) {
                        string field_enc = pair_enc.substr(0, pos);
                        string value_enc = pair_enc.substr(pos + 1);
                        hash[urlDecode(field_enc)] = urlDecode(value_enc);
                    }
                }
                hash_store[urlDecode(key_enc)] = hash;
            }
        } else if (type == 'E') {
            string key_enc;
            long long remaining_sec;
            if (iss >> key_enc >> remaining_sec) {
                if (remaining_sec > 0) {
                    expiry_map[urlDecode(key_enc)] = chrono::steady_clock::now() + chrono::seconds(remaining_sec);
                }
            }
        }
    }
    return true;
}

// AOF File Persistence
void RedisDatabase::appendToAOF(const vector<string>& tokens) {
    lock_guard<mutex> lock(aof_mutex);
    if (replaying_aof) return;

    if (!aof_stream.is_open()) {
        aof_stream.open("appendonly.aof", ios::app | ios::binary);
    }
    if (aof_stream) {
        aof_stream << "*" << tokens.size() << "\r\n";
        for (const auto& token : tokens) {
            aof_stream << "$" << token.size() << "\r\n" << token << "\r\n";
        }
        aof_stream.flush();
    }
}

void RedisDatabase::setReplayingAOF(bool replaying) {
    lock_guard<mutex> lock(aof_mutex);
    replaying_aof = replaying;
}

bool RedisDatabase::loadFromAOF(const string& filename) {
    ifstream ifs(filename, ios::binary);
    if (!ifs) return false;

    string file_content((istreambuf_iterator<char>(ifs)), istreambuf_iterator<char>());
    size_t pos = 0;
    RedisCommandHandler replayHandler(-1);
    
    setReplayingAOF(true);
    while (pos < file_content.size()) {
        size_t bytes_consumed = 0;
        auto tokens = parseRespCommand(file_content.substr(pos), bytes_consumed);
        if (bytes_consumed == 0) break;
        
        if (!tokens.empty()) {
            replayHandler.processCommandDirect(tokens);
        }
        pos += bytes_consumed;
    }
    setReplayingAOF(false);
    return true;
}

// Metrics getters (locked)
size_t RedisDatabase::getKeyCount() {
    lock_guard<recursive_mutex> lock(db_mutex);
    return kv_store.size() + list_store.size() + hash_store.size();
}

size_t RedisDatabase::getStringKeyCount() {
    lock_guard<recursive_mutex> lock(db_mutex);
    return kv_store.size();
}

size_t RedisDatabase::getListKeyCount() {
    lock_guard<recursive_mutex> lock(db_mutex);
    return list_store.size();
}

size_t RedisDatabase::getHashKeyCount() {
    lock_guard<recursive_mutex> lock(db_mutex);
    return hash_store.size();
}

size_t RedisDatabase::getTTLKeyCount() {
    lock_guard<recursive_mutex> lock(db_mutex);
    return expiry_map.size();
}
