#include "../include/Logger.h"
#include <chrono>
#include <iomanip>
#include <sstream>
#include <iostream>

using namespace std;

Logger& Logger::getInstance() {
    static Logger instance;
    return instance;
}

void Logger::log(const string& msg) {
    lock_guard<mutex> lock(log_mutex);
    
    // Get current local time
    auto now = chrono::system_clock::to_time_t(chrono::system_clock::now());
    struct tm timeinfo;
#ifdef _WIN32
    localtime_s(&timeinfo, &now);
#else
    localtime_r(&now, &timeinfo);
#endif

    ostringstream oss;
    oss << "[" << put_time(&timeinfo, "%H:%M:%S") << "] " << msg;
    string formatted = oss.str();

    logs.push_back(formatted);
    if (logs.size() > max_logs) {
        logs.erase(logs.begin());
    }
    
    // Also write to standard error if needed, but dashboard will pull from logs
}

vector<string> Logger::getRecentLogs(size_t limit) {
    lock_guard<mutex> lock(log_mutex);
    vector<string> result;
    if (logs.empty()) return result;
    
    size_t count = min(limit, logs.size());
    result.assign(logs.end() - count, logs.end());
    return result;
}
