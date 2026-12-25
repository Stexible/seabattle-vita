#pragma once

#include <string>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace naval_net {

struct HttpResponse {
    long status = 0;
    std::string body;
    std::string sessionCookie;
};

// Initializes the Vita network stack and the statically linked libcurl backend.
bool initialize(std::string& error);
void shutdown();

// Performs an HTTPS request against the existing SeaBattle service.
// TLS peer and hostname verification are mandatory.
bool request(const std::string& method,
             const std::string& path,
             const std::string& jsonBody,
             const std::string& sessionCookie,
             HttpResponse& response,
             std::string& error);

struct SocketEvent { std::string name; std::string payload; };
class SocketIoClient {
public:
    SocketIoClient() = default;
    ~SocketIoClient();
    bool connect(const std::string& sessionCookie, std::string& error);
    bool emit(const std::string& event, const std::string& jsonPayload, std::string& error);
    std::vector<SocketEvent> takeEvents();
    void disconnect();
    bool connected() const { return connected_.load(); }
private:
    std::atomic<bool> running_{false};
    std::atomic<bool> connected_{false};
    std::thread pollThread_;
    std::thread sendThread_;
    std::mutex sendMutex_;
    std::condition_variable sendCv_;
    std::deque<std::pair<std::string, std::string>> sendQueue_;
    std::mutex postMutex_;
    std::atomic<bool> sendRunning_{false};
    std::mutex eventsMutex_;
    std::deque<SocketEvent> events_;
    std::string sid_;
    std::string cookie_;
    std::atomic<unsigned int> requestCounter_{0};
    bool postPacket(const std::string& packet, std::string& error);
    void sendLoop();
    void pollLoop();
};
} // namespace naval_net
