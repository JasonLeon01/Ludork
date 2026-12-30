#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace ludork::launcher {

enum class SessionStatus {
    Missing,
    Running,
    Clean,
    Forwarded,
    Crashed,
};

std::filesystem::path resolveEditorLogDirectory();
std::filesystem::path buildSessionFilePath(const std::string& token);
SessionStatus readSessionStatus(const std::filesystem::path& sessionPath);
void removeSessionFile(const std::filesystem::path& sessionPath);
bool shouldShowCrashReport(SessionStatus status, bool hasExitCode,
                           std::uint32_t exitCode);

}  // namespace ludork::launcher
