#ifndef REDIS_SERVER_H
#define REDIS_SERVER_H

#include <string>
#include <atomic>

class RedisServer {
public:
    RedisServer(int port);
    void run();
    void shutdown();
    bool isRunning() const; // Getter for dashboard status tracking

    static int getActiveConnections();
    static int getCommandsProcessed();
    static void incrementCommandsProcessed();

private:
    int port;
    int server_socket;
    std::atomic<bool> running;

    // Setup signal handling for graceful shutdown (ctrl + c) 
    void setupSignalHandler();

    static std::atomic<int> active_connections;
    static std::atomic<int> commands_processed;
};

#endif