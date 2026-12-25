#include "network.hpp"

#include <curl/curl.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>

#include <cerrno>
#include <fcntl.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

constexpr const char* kApiBase = "https://seabattle.duckdns.org:3001";
constexpr const char* kCaBundle = "app0:assets/cacert.pem";
constexpr std::size_t kNetMemorySize = 1024 * 1024;
constexpr std::size_t kMaxResponseSize = 1024 * 1024;

void* g_netMemory = nullptr;
bool g_netModuleLoaded = false;
bool g_netInitialized = false;
bool g_netCtlInitialized = false;
bool g_curlInitialized = false;

size_t writeBody(char* data, size_t size, size_t count, void* userdata) {
    const size_t bytes = size * count;
    auto* output = static_cast<std::string*>(userdata);
    if (!output || bytes > kMaxResponseSize - output->size()) return 0;
    output->append(data, bytes);
    return bytes;
}

size_t readHeaders(char* data, size_t size, size_t count, void* userdata) {
    const size_t bytes = size * count;
    auto* cookie = static_cast<std::string*>(userdata);
    if (!cookie || bytes < 11) return bytes;

    constexpr char prefix[] = "Set-Cookie:";
    if (std::strncmp(data, prefix, sizeof(prefix) - 1) != 0) return bytes;

    const std::string header(data, bytes);
    const std::string key = "connect.sid=";
    const auto start = header.find(key);
    if (start == std::string::npos) return bytes;
    const auto valueStart = start + key.size();
    const auto end = header.find(';', valueStart);
    *cookie = header.substr(valueStart, end == std::string::npos
        ? std::string::npos : end - valueStart);
    return bytes;
}

} // namespace

extern "C" {
// SceNet does not implement F_SETFD. libcurl treats that unsupported call as
// fatal, so accept this one operation while leaving other unsupported calls
// explicitly unavailable.
int __wrap_fcntl(int, int command, ...) {
    if (command == F_SETFD) return 0;
    errno = ENOSYS;
    return -1;
}
}

namespace naval_net {

bool initialize(std::string& error) {
    if (g_curlInitialized) return true;

    int result = sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    if (result < 0) {
        error = "Не удалось загрузить сетевой модуль Vita";
        return false;
    }
    g_netModuleLoaded = true;

    g_netMemory = std::malloc(kNetMemorySize);
    if (!g_netMemory) {
        error = "Недостаточно памяти для сетевого стека";
        shutdown();
        return false;
    }

    SceNetInitParam netParams{};
    netParams.memory = g_netMemory;
    netParams.size = static_cast<int>(kNetMemorySize);
    netParams.flags = 0;
    result = sceNetInit(&netParams);
    if (result < 0) {
        error = "Не удалось инициализировать сетевой стек Vita";
        shutdown();
        return false;
    }
    g_netInitialized = true;

    result = sceNetCtlInit();
    if (result < 0) {
        error = "Не удалось инициализировать управление сетью Vita";
        shutdown();
        return false;
    }
    g_netCtlInitialized = true;

    const CURLcode curlResult = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (curlResult != CURLE_OK) {
        error = "Не удалось инициализировать HTTPS-клиент";
        shutdown();
        return false;
    }
    g_curlInitialized = true;
    return true;
}

void shutdown() {
    if (g_curlInitialized) {
        curl_global_cleanup();
        g_curlInitialized = false;
    }
    if (g_netCtlInitialized) {
        sceNetCtlTerm();
        g_netCtlInitialized = false;
    }
    if (g_netInitialized) {
        sceNetTerm();
        g_netInitialized = false;
    }
    if (g_netModuleLoaded) {
        sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
        g_netModuleLoaded = false;
    }
    std::free(g_netMemory);
    g_netMemory = nullptr;
}

bool request(const std::string& method,
             const std::string& path,
             const std::string& jsonBody,
             const std::string& sessionCookie,
             HttpResponse& response,
             std::string& error) {
    response = {};
    if (!g_curlInitialized) {
        error = "Сетевой клиент ещё не инициализирован";
        return false;
    }
    if (path.empty() || path.front() != '/') {
        error = "Некорректный адрес API";
        return false;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        error = "Не удалось создать HTTPS-запрос";
        return false;
    }

    const std::string url = std::string(kApiBase) + path;
    char errorBuffer[CURL_ERROR_SIZE]{};
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Accept: application/json");
    if (method == "POST") {
        headers = curl_slist_append(headers, "Content-Type: application/json");
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "NavalStrikeVita/1.0");
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errorBuffer);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeBody);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, readHeaders);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &response.sessionCookie);
    curl_easy_setopt(curl, CURLOPT_CAINFO, kCaBundle);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);

    if (!sessionCookie.empty()) {
        const std::string cookie = "connect.sid=" + sessionCookie;
        curl_easy_setopt(curl, CURLOPT_COOKIE, cookie.c_str());
    }

    if (method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonBody.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,
                         static_cast<long>(jsonBody.size()));
    } else if (method != "GET") {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
        if (!jsonBody.empty()) {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonBody.c_str());
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,
                             static_cast<long>(jsonBody.size()));
        }
    }

    const CURLcode result = curl_easy_perform(curl);
    if (result == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.status);
    } else {
        error = errorBuffer[0] ? errorBuffer : curl_easy_strerror(result);
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return result == CURLE_OK;
}

} // namespace naval_net
