#ifndef PUB_SUB_MANAGER_H
#define PUB_SUB_MANAGER_H

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <mutex>

class PubSubManager {
public:
    static PubSubManager& getInstance();
    void subscribe(int client_socket, const std::string& channel);
    void unsubscribe(int client_socket, const std::string& channel);
    void unsubscribeAll(int client_socket, std::vector<std::string>& unsubscribed_channels);
    int publish(const std::string& channel, const std::string& message);
    size_t getSubscriptionCount(int client_socket);
private:
    PubSubManager() = default;
    std::mutex ps_mutex;
    // Map of channel -> set of client sockets
    std::unordered_map<std::string, std::unordered_set<int>> channel_subscribers;
    // Map of client socket -> set of channels
    std::unordered_map<int, std::unordered_set<std::string>> client_subscriptions;
};

#endif
