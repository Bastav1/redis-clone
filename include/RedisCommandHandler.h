#ifndef REDIS_COMMAND_HANDLER_H
#define REDIS_COMMAND_HANDLER_H

#include <string>
#include <vector>

using namespace std;

class RedisCommandHandler {
public:
    RedisCommandHandler(int client_socket);
    ~RedisCommandHandler();
    
    // Process a command stream and return a RESP response, updating bytes_consumed
    string processCommand(const string& commandLine, size_t &bytes_consumed);
    
    // Direct command execution (for AOF replayer)
    string processCommandDirect(const vector<string>& tokens);
    
private:
    int client_socket;
};

// Expose RESP parser for AOF replayer
vector<string> parseRespCommand(const string &input, size_t &bytes_consumed);

#endif
