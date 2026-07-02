#ifndef LOGGER_H
#define LOGGER_H

#include <string>
#include <vector>
#include <mutex>

class Logger {
public:
    static Logger& getInstance();
    void log(const std::string& msg);
    std::vector<std::string> getRecentLogs(size_t limit);
private:
    Logger() = default;
    std::mutex log_mutex;
    std::vector<std::string> logs;
    const size_t max_logs = 100;
};

#endif
