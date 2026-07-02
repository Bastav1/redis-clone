#include "../include/PubSubManager.h"
#include "../include/Logger.h"

#include <winsock2.h>
#include <iostream>

using namespace std;

PubSubManager& PubSubManager::getInstance() {
    static PubSubManager instance;
    return instance;
}

void PubSubManager::subscribe(int client_socket, const string& channel) {
    lock_guard<mutex> lock(ps_mutex);
    channel_subscribers[channel].insert(client_socket);
    client_subscriptions[client_socket].insert(channel);
    Logger::getInstance().log("Client socket " + to_string(client_socket) + " subscribed to channel: " + channel);
}

void PubSubManager::unsubscribe(int client_socket, const string& channel) {
    lock_guard<mutex> lock(ps_mutex);
    
    // Remove client from channel subscribers
    auto itChan = channel_subscribers.find(channel);
    if (itChan != channel_subscribers.end()) {
        itChan->second.erase(client_socket);
        if (itChan->second.empty()) {
            channel_subscribers.erase(itChan);
        }
    }
    
    // Remove channel from client subscriptions
    auto itClient = client_subscriptions.find(client_socket);
    if (itClient != client_subscriptions.end()) {
        itClient->second.erase(channel);
        if (itClient->second.empty()) {
            client_subscriptions.erase(itClient);
        }
    }
    Logger::getInstance().log("Client socket " + to_string(client_socket) + " unsubscribed from channel: " + channel);
}

void PubSubManager::unsubscribeAll(int client_socket, vector<string>& unsubscribed_channels) {
    lock_guard<mutex> lock(ps_mutex);
    unsubscribed_channels.clear();
    
    auto itClient = client_subscriptions.find(client_socket);
    if (itClient != client_subscriptions.end()) {
        for (const auto& channel : itClient->second) {
            unsubscribed_channels.push_back(channel);
            // Remove from channel subscribers
            auto itChan = channel_subscribers.find(channel);
            if (itChan != channel_subscribers.end()) {
                itChan->second.erase(client_socket);
                if (itChan->second.empty()) {
                    channel_subscribers.erase(itChan);
                }
            }
        }
        client_subscriptions.erase(itClient);
    }
    if (!unsubscribed_channels.empty()) {
        Logger::getInstance().log("Client socket " + to_string(client_socket) + " unsubscribed from all channels");
    }
}

int PubSubManager::publish(const string& channel, const string& message) {
    lock_guard<mutex> lock(ps_mutex);
    auto itChan = channel_subscribers.find(channel);
    if (itChan == channel_subscribers.end()) {
        return 0; // No subscribers
    }
    
    // Format message in RESP format:
    // *3\r\n$7\r\nmessage\r\n$<chan_len>\r\n<channel>\r\n$<msg_len>\r\n<msg>\r\n
    string response = "*3\r\n$7\r\nmessage\r\n$" + to_string(channel.size()) + "\r\n" + channel + 
                      "\r\n$" + to_string(message.size()) + "\r\n" + message + "\r\n";
                      
    int count = 0;
    for (int subscriber_socket : itChan->second) {
        if (subscriber_socket != -1) {
            ssize_t bytes_sent = send(subscriber_socket, response.c_str(), response.size(), 0);
            if (bytes_sent > 0) {
                count++;
            }
        }
    }
    return count;
}

size_t PubSubManager::getSubscriptionCount(int client_socket) {
    lock_guard<mutex> lock(ps_mutex);
    auto it = client_subscriptions.find(client_socket);
    if (it != client_subscriptions.end()) {
        return it->second.size();
    }
    return 0;
}
