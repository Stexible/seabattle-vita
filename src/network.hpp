#pragma once

#include <string>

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

} // namespace naval_net
