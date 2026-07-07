#include "../include/RedisServer.h"
#include "../include/RedisDatabase.h"
#include "../include/Logger.h"
#include <iostream>
#include <thread>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <fstream>

#ifdef _WIN32
    #include <io.h>
    #define isatty _isatty
    #define fileno _fileno
#else
    #include <unistd.h>
#endif

using namespace std;

// Real-time console UI dashboard using ANSI escapes
void drawDashboard(int port, chrono::steady_clock::time_point startTime) {
    cout << "\033[H\033[2J\033[3J"; // ANSI clear screen and move cursor home
    
    auto now = chrono::steady_clock::now();
    auto uptime = chrono::duration_cast<chrono::seconds>(now - startTime).count();
    int hrs = uptime / 3600;
    int mins = (uptime % 3600) / 60;
    int secs = uptime % 60;

    RedisDatabase& db = RedisDatabase::getInstance();
    
    ostringstream uptStream;
    uptStream << setfill('0') << setw(2) << hrs << ":"
              << setw(2) << mins << ":"
              << setw(2) << secs;

    cout << "\033[1;36m========================================================\033[0m\n";
    cout << "\033[1;32m      ⚡ REDIS-STYLE IN-MEMORY SERVER DASHBOARD ⚡       \033[0m\n";
    cout << "\033[1;36m========================================================\033[0m\n";
    cout << "  \033[1mPort:\033[0m            " << port << "          |  \033[1mStatus:\033[0m          \033[1;32mRUNNING\033[0m\n";
    cout << "  \033[1mUptime:\033[0m          " << uptStream.str() << "    |  \033[1mActive Conns:\033[0m    " << RedisServer::getActiveConnections() << "\n";
    cout << "  \033[1mCommands Run:\033[0m    " << RedisServer::getCommandsProcessed() << "         |  \033[1mTTL Keys:\033[0m        " << db.getTTLKeyCount() << "\n";
    cout << "\033[1;36m--------------------------------------------------------\033[0m\n";
    cout << "\033[1;35m  DATABASE METRICS:\033[0m\n";
    cout << "    Total Keys:     " << db.getKeyCount() << "\n";
    cout << "    Strings:        " << db.getStringKeyCount() << "\n";
    cout << "    Lists:          " << db.getListKeyCount() << "\n";
    cout << "    Hashes:         " << db.getHashKeyCount() << "\n";
    cout << "\033[1;36m--------------------------------------------------------\033[0m\n";
    cout << "\033[1;33m  RECENT ACTIVITIES:\033[0m\n";
    
    auto recentLogs = Logger::getInstance().getRecentLogs(6);
    if (recentLogs.empty()) {
        cout << "    (No activity logged yet)\n";
    } else {
        for (const auto& log : recentLogs) {
            cout << "    " << log << "\n";
        }
        for (size_t i = recentLogs.size(); i < 6; ++i) {
            cout << "\n";
        }
    }
    cout << "\033[1;36m========================================================\033[0m\n";
    cout << "  \033[90mPress Ctrl+C to shut down gracefully and save data.\033[0m\n";
    cout << flush;
}

// Fallback line-by-line logger if output is piped or redirected
void printLogFallback() {
    static size_t last_log_idx = 0;
    auto logs = Logger::getInstance().getRecentLogs(100);
    if (logs.size() > last_log_idx) {
        for (size_t i = last_log_idx; i < logs.size(); ++i) {
            cout << logs[i] << "\n";
        }
        last_log_idx = logs.size();
    }
}

int main(int argc, char* argv[]) {
    int port = 6379; // default
    if (argc >= 2) {
        try {
            port = stoi(argv[1]);
        } catch (...) {
            cerr << "Invalid port argument. Using default 6379.\n";
        }
    }

    // Check if output is a terminal
    bool is_tty = isatty(fileno(stdout));

    Logger::getInstance().log("Starting Redis server...");

    // Recover database: Load AOF if present, fallback to RDB
    RedisDatabase& db = RedisDatabase::getInstance();
    ifstream aof_test("appendonly.aof");
    bool loaded = false;
    if (aof_test.good()) {
        aof_test.close();
        if (db.loadFromAOF("appendonly.aof")) {
            Logger::getInstance().log("Database recovered successfully from appendonly.aof");
            loaded = true;
        } else {
            Logger::getInstance().log("WARNING: Failed to parse appendonly.aof");
        }
    }
    
    if (!loaded) {
        if (db.load("dump.my_rdb")) {
            Logger::getInstance().log("Database recovered successfully from dump.my_rdb");
        } else {
            Logger::getInstance().log("No persistence file found. Initializing empty database.");
        }
    }

    RedisServer server(port);

    // Auto RDB backup every 300 seconds (5 minutes)
    std::thread persistenceThread([]() {
        while (true) {
            std::this_thread::sleep_for(std::chrono::seconds(300));
            if (RedisDatabase::getInstance().dump("dump.my_rdb")) {
                Logger::getInstance().log("Database auto-dumped to dump.my_rdb");
            } else {
                Logger::getInstance().log("ERROR: Database auto-dump failed");
            }
        }
    });
    persistenceThread.detach();

    // Start server accept loop in background thread
    std::thread serverThread([&server]() {
        server.run();
    });

    auto startTime = chrono::steady_clock::now();

    // Main thread updates GUI dashboard or prints fallback stdout logs
    while (server.isRunning()) {
        if (is_tty) {
            drawDashboard(port, startTime);
        } else {
            printLogFallback();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }

    // Join TCP server thread to ensure graceful socket teardown
    if (serverThread.joinable()) {
        serverThread.join();
    }

    if (is_tty) {
        cout << "\033[H\033[2J\033[3J"; // Clear screen one last time
        cout << "Redis Server stopped cleanly. Goodbye!\n";
    } else {
        printLogFallback();
        cout << "Redis Server stopped cleanly. Goodbye!\n";
    }

    return 0;
}