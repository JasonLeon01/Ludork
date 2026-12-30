#include "PlatformLaunch.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace ludork::launcher {

namespace {

std::string toLowerAscii(std::string_view value) {
    std::string result(value);
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char ch) {
                       return static_cast<char>(std::tolower(ch));
                   });
    return result;
}

bool isCrashMonitorDisabledByEnvironment() {
    const char* value = std::getenv("LUDORK_DISABLE_CRASH_MONITOR");
    return value != nullptr && std::string_view(value) == "1";
}

}  // namespace

bool isPassThroughCliArgument(const std::string_view argument) {
    if (argument == "--mcp" || argument == "--export-project" ||
        argument == "--check-build-info" || argument == "--crash-report" ||
        argument == "--crash-monitor") {
        return true;
    }
    const std::string lowered = toLowerAscii(argument);
    return lowered == "--compile-locale" ||
           lowered == "--notify-shell-association-changed";
}

bool shouldBypassCrashMonitor(const std::vector<std::string>& arguments) {
    if (isCrashMonitorDisabledByEnvironment()) {
        return true;
    }
    for (const std::string& argument : arguments) {
        if (argument.rfind("-psn_", 0) == 0) {
            continue;
        }
        return isPassThroughCliArgument(argument);
    }
    return false;
}

}  // namespace ludork::launcher
