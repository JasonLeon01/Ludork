#include "SessionState.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <string_view>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <vector>
#endif

namespace ludork::launcher {

namespace {

std::string trimAscii(std::string_view input) {
    std::size_t begin = 0;
    while (begin < input.size() &&
           std::isspace(static_cast<unsigned char>(input[begin])) != 0) {
        ++begin;
    }
    std::size_t end = input.size();
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(input[end - 1])) != 0) {
        --end;
    }
    return std::string(input.substr(begin, end - begin));
}

std::string toLowerAscii(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) {
                       return static_cast<char>(std::tolower(ch));
                   });
    return value;
}

#if defined(_WIN32)
std::filesystem::path readHomeDirectory() {
    const DWORD required = GetEnvironmentVariableW(L"USERPROFILE", nullptr, 0);
    if (required == 0) {
        return {};
    }
    std::vector<wchar_t> buffer(required);
    const DWORD length =
        GetEnvironmentVariableW(L"USERPROFILE", buffer.data(), required);
    if (length == 0 || length >= required) {
        return {};
    }
    return std::filesystem::path(std::wstring(buffer.data(), length));
}
#else
std::filesystem::path readHomeDirectory() {
    const char* home = std::getenv("HOME");
    if (home == nullptr || home[0] == '\0') {
        return {};
    }
    return std::filesystem::path(home);
}
#endif

}  // namespace

std::filesystem::path resolveEditorLogDirectory() {
    const std::filesystem::path home = readHomeDirectory();
    if (home.empty()) {
        return {};
    }
    return home / "Ludork" / "Log" / "Editor";
}

std::filesystem::path buildSessionFilePath(const std::string& token) {
    const std::filesystem::path directory = resolveEditorLogDirectory();
    if (directory.empty()) {
        return {};
    }
    return directory / ("Session-" + token + ".state");
}

SessionStatus readSessionStatus(const std::filesystem::path& sessionPath) {
    if (sessionPath.empty()) {
        return SessionStatus::Missing;
    }
    std::error_code existsError;
    if (!std::filesystem::exists(sessionPath, existsError) || existsError) {
        return SessionStatus::Missing;
    }
    std::ifstream stream(sessionPath, std::ios::in | std::ios::binary);
    if (!stream.is_open()) {
        return SessionStatus::Running;
    }
    std::string line;
    while (std::getline(stream, line)) {
        const std::size_t separator = line.find('=');
        if (separator == std::string::npos) {
            continue;
        }
        const std::string key = toLowerAscii(
            trimAscii(std::string_view(line).substr(0, separator)));
        if (key != "status") {
            continue;
        }
        const std::string value = toLowerAscii(
            trimAscii(std::string_view(line).substr(separator + 1)));
        if (value == "clean") {
            return SessionStatus::Clean;
        }
        if (value == "forwarded") {
            return SessionStatus::Forwarded;
        }
        if (value == "crashed") {
            return SessionStatus::Crashed;
        }
        if (value == "running") {
            return SessionStatus::Running;
        }
    }
    return SessionStatus::Running;
}

void removeSessionFile(const std::filesystem::path& sessionPath) {
    if (sessionPath.empty()) {
        return;
    }
    std::error_code ec;
    std::filesystem::remove(sessionPath, ec);
}

bool shouldShowCrashReport(const SessionStatus status, const bool hasExitCode,
                           const std::uint32_t exitCode) {
    switch (status) {
        case SessionStatus::Crashed:
        case SessionStatus::Running:
            return true;
        case SessionStatus::Clean:
        case SessionStatus::Forwarded:
            return false;
        case SessionStatus::Missing:
            return hasExitCode && exitCode != 0;
    }
    return false;
}

}  // namespace ludork::launcher
