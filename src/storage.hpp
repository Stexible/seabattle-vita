#pragma once

#include <algorithm>
#include <cstdio>
#include <stdio.h>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace naval_storage {

struct Settings {
    int volume = 85;
    int language = 0;
    std::string offlineNickname = "Игрок";
    std::string sessionCookie;
};

inline std::string hexEncode(const std::string& value) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(value.size() * 2);
    for (unsigned char c : value) {
        out.push_back(digits[c >> 4]);
        out.push_back(digits[c & 15]);
    }
    return out;
}

inline bool hexDecode(const std::string& value, std::string& out) {
    if (value.size() % 2) return false;
    out.clear();
    out.reserve(value.size() / 2);
    auto digit = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < value.size(); i += 2) {
        const int hi = digit(value[i]), lo = digit(value[i + 1]);
        if (hi < 0 || lo < 0) return false;
        out.push_back(static_cast<char>((hi << 4) | lo));
    }
    return true;
}

inline bool save(const Settings& settings) {
    constexpr const char* directory = "ux0:data/NavalStrikeVita";
    constexpr const char* path = "ux0:data/NavalStrikeVita/settings.tmp";
    constexpr const char* finalPath = "ux0:data/NavalStrikeVita/settings.dat";
    if (mkdir("ux0:data", 0700) != 0 && access("ux0:data", F_OK) != 0) return false;
    if (mkdir(directory, 0700) != 0 && access(directory, F_OK) != 0) return false;

    FILE* file = std::fopen(path, "wb");
    if (!file) return false;
    const std::string nickname = hexEncode(settings.offlineNickname);
    const std::string cookie = hexEncode(settings.sessionCookie);
    const int volume = std::clamp(settings.volume, 0, 100);
    const int language = std::clamp(settings.language, 0, 1);
    const bool written =
        std::fprintf(file, "NSV1\n%d\n%d\n%s\n%s\n",
                     volume, language, nickname.c_str(), cookie.c_str()) > 0;
    const bool synced = written && std::fflush(file) == 0 && fsync(::fileno(file)) == 0;
    const bool closed = std::fclose(file) == 0;
    if (!synced || !closed) {
        std::remove(path);
        return false;
    }
    chmod(path, 0600);
    if (std::rename(path, finalPath) != 0) {
        std::remove(path);
        return false;
    }
    chmod(finalPath, 0600);
    return true;
}

inline bool load(Settings& settings) {
    constexpr const char* path = "ux0:data/NavalStrikeVita/settings.dat";
    FILE* file = std::fopen(path, "rb");
    if (!file) return false;

    char magic[8]{}, volumeLine[16]{}, languageLine[16]{};
    char nicknameLine[512]{}, cookieLine[2048]{};
    const bool read = std::fgets(magic, sizeof(magic), file) &&
        std::fgets(volumeLine, sizeof(volumeLine), file) &&
        std::fgets(languageLine, sizeof(languageLine), file) &&
        std::fgets(nicknameLine, sizeof(nicknameLine), file) &&
        std::fgets(cookieLine, sizeof(cookieLine), file);
    std::fclose(file);
    if (!read || std::strcmp(magic, "NSV1\n") != 0) return false;

    char* end = nullptr;
    const long volume = std::strtol(volumeLine, &end, 10);
    if (end == volumeLine || volume < 0 || volume > 100) return false;
    const long language = std::strtol(languageLine, &end, 10);
    if (end == languageLine || language < 0 || language > 1) return false;

    auto trim = [](char* line) {
        const std::size_t n = std::strlen(line);
        if (n && line[n - 1] == '\n') line[n - 1] = '\0';
    };
    trim(nicknameLine);
    trim(cookieLine);
    std::string nickname, cookie;
    if (!hexDecode(nicknameLine, nickname) || !hexDecode(cookieLine, cookie)) return false;
    if (nickname.empty() || nickname.size() > 96 || cookie.size() > 1024) return false;

    settings.volume = static_cast<int>(volume);
    settings.language = static_cast<int>(language);
    settings.offlineNickname = nickname;
    settings.sessionCookie = cookie;
    return true;
}

} // namespace naval_storage
