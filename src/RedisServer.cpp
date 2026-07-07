#include "../include/RedisServer.h"
#include "../include/RedisCommandHandler.h"
#include "../include/RedisDatabase.h"
#include "../include/Logger.h"

#include <iostream>
#include <vector>
#include <thread>
#include <cstring>
#include <signal.h>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    #define CLOSESOCK closesocket
#else
    #include <sys/socket.h>
    #include <unistd.h>
    #include <netinet/in.h>
    #define CLOSESOCK close
    #define INVALID_SOCKET (-1)
#endif

using namespace std;

// Initialize static members
std::atomic<int> RedisServer::active_connections{0};
std::atomic<int> RedisServer::commands_processed{0};

int RedisServer::getActiveConnections() {
    return active_connections.load();
}

int RedisServer::getCommandsProcessed() {
    return commands_processed.load();
}

void RedisServer::incrementCommandsProcessed() {
    commands_processed++;
}

bool RedisServer::isRunning() const {
    return running.load();
}

// Global pointer for signal handling
static RedisServer* globalServer = nullptr;

void signalHandler(int signum) {
    if (globalServer) {
        Logger::getInstance().log("Caught signal " + to_string(signum) + ", initiating shutdown...");
        globalServer->shutdown();
    }
}

void RedisServer::setupSignalHandler() {
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN); // Ignore broken pipes (e.g. client disconnects mid-send)
#endif
}

RedisServer::RedisServer(int port) : port(port), server_socket(INVALID_SOCKET), running(true) {
    globalServer = this;
    setupSignalHandler();
#ifdef _WIN32
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif
}

void RedisServer::shutdown() {
    if (!running) return;
    running = false;
    if (server_socket != INVALID_SOCKET) {
        // Before shutdown, persist the database to RDB
        if (RedisDatabase::getInstance().dump("dump.my_rdb")) {
            Logger::getInstance().log("Database persisted to dump.my_rdb successfully on shutdown");
        } else {
            Logger::getInstance().log("ERROR: Database failed to persist to dump.my_rdb on shutdown");
        }
        CLOSESOCK(server_socket);
        server_socket = INVALID_SOCKET;
    }
#ifdef _WIN32
    WSACleanup();
#endif
}

void RedisServer::run() {
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket == INVALID_SOCKET) {
        Logger::getInstance().log("ERROR: Creating server socket failed");
        cerr << "Error Creating Server Socket\n";
        return;
    }

    int opt = 1;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port);
    serverAddr.sin_addr.s_addr = INADDR_ANY;

    if (bind(server_socket, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
        Logger::getInstance().log("ERROR: Binding server socket failed");
        cerr << "Error Binding Server Socket\n";
        CLOSESOCK(server_socket);
        server_socket = INVALID_SOCKET;
        return;
    }

    if (listen(server_socket, 128) < 0) {
        Logger::getInstance().log("ERROR: Listening on server socket failed");
        cerr << "Error Listening On Server Socket\n";
        CLOSESOCK(server_socket);
        server_socket = INVALID_SOCKET;
        return;
    }

    Logger::getInstance().log("Redis Server Listening On Port " + to_string(port));

    while (running) {
        socket_t client_socket = accept(server_socket, nullptr, nullptr);
        if (client_socket == INVALID_SOCKET) {
            if (running) {
                Logger::getInstance().log("ERROR: Accepting client connection failed");
            }
            break;
        }

        active_connections++;
        
        // Spawn client thread and detach immediately to avoid tracking vector leaks
        std::thread([client_socket]() {
            Logger::getInstance().log("Connection accepted (socket " + to_string(client_socket) + ")");
            RedisCommandHandler cmdHandler(client_socket);
            
            string connection_buffer;
            char buffer[2048];
            
            while (true) {
                int bytes = recv(client_socket, buffer, sizeof(buffer), 0);
                if (bytes <= 0) {
                    break; // Connection closed or error
                }
                connection_buffer.append(buffer, bytes);
                
                // Process all fully read commands in the stream
                while (true) {
                    size_t bytes_consumed = 0;
                    string response = cmdHandler.processCommand(connection_buffer, bytes_consumed);
                    
                    if (bytes_consumed == 0) {
                        break; // Command is incomplete, wait for more packets
                    }
                    
                    RedisServer::incrementCommandsProcessed();
                    if (!response.empty()) {
                        send(client_socket, response.c_str(), response.size(), 0);
                    }
                    connection_buffer.erase(0, bytes_consumed);
                }
            }
            
            Logger::getInstance().log("Connection closed (socket " + to_string(client_socket) + ")");
            CLOSESOCK(client_socket);
            active_connections--;
        }).detach();
    }
}
