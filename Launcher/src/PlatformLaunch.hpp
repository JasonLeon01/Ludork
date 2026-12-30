#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ludork::launcher {

bool isPassThroughCliArgument(std::string_view argument);
bool shouldBypassCrashMonitor(const std::vector<std::string>& arguments);

#if defined(_WIN32)
int runWindowsLauncher(const wchar_t* rawArguments);
#else
int runPosixLauncher(int argc, char** argv);
#endif

}  // namespace ludork::launcher
