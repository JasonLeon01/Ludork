#include "PlatformLaunch.hpp"

#include "SessionState.hpp"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ludork::launcher {

namespace {

constexpr std::size_t MaximumPathLength = 32768;
constexpr std::array<DWORD, 3> StandardHandleIds{
    STD_INPUT_HANDLE,
    STD_OUTPUT_HANDLE,
    STD_ERROR_HANDLE,
};

struct ChildStartup {
    STARTUPINFOEXW info{};
    std::array<HANDLE, StandardHandleIds.size()> inheritedHandles{};
    void* attributeStorage = nullptr;
    BOOL inheritHandles = FALSE;
    DWORD creationFlags = 0;

    ChildStartup() = default;
    ~ChildStartup() {
        release();
    }

    ChildStartup(const ChildStartup&) = delete;
    ChildStartup& operator=(const ChildStartup&) = delete;

    void release() {
        if (info.lpAttributeList != nullptr) {
            DeleteProcThreadAttributeList(info.lpAttributeList);
            info.lpAttributeList = nullptr;
        }
        if (attributeStorage != nullptr) {
            HeapFree(GetProcessHeap(), 0, attributeStorage);
            attributeStorage = nullptr;
        }
        for (HANDLE& handle : inheritedHandles) {
            if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
                CloseHandle(handle);
            }
            handle = nullptr;
        }
    }
};

std::wstring formatErrorMessage(const std::wstring& action, const DWORD error) {
    wchar_t* rawMessage = nullptr;
    const DWORD size = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, error, 0, reinterpret_cast<wchar_t*>(&rawMessage), 0, nullptr);
    std::wstring message = action + L" failed";
    if (size != 0 && rawMessage != nullptr) {
        std::wstring detail(rawMessage, size);
        while (!detail.empty() &&
               (detail.back() == L'\r' || detail.back() == L'\n')) {
            detail.pop_back();
        }
        message += L": ";
        message += detail;
    }
    message += L" (" + std::to_wstring(error) + L")";
    if (rawMessage != nullptr) {
        LocalFree(rawMessage);
    }
    return message;
}

int reportError(const std::wstring& action, const DWORD error) {
    const std::wstring message = formatErrorMessage(action, error);
    MessageBoxW(nullptr, message.c_str(), L"Ludork", MB_OK | MB_ICONERROR);
    return error == ERROR_SUCCESS ? 1 : static_cast<int>(error);
}

bool executablePath(std::wstring& result) {
    std::vector<wchar_t> buffer(MAX_PATH);
    while (true) {
        const DWORD length = GetModuleFileNameW(
            nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            return false;
        }
        if (length < buffer.size()) {
            result.assign(buffer.data(), length);
            return true;
        }
        if (buffer.size() == MaximumPathLength) {
            break;
        }
        buffer.resize(std::min(buffer.size() * 2, MaximumPathLength));
    }
    SetLastError(ERROR_FILENAME_EXCED_RANGE);
    return false;
}

bool usableHandle(const HANDLE handle) {
    return handle != nullptr && handle != INVALID_HANDLE_VALUE;
}

HANDLE createNullHandle(const DWORD standardHandle) {
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.bInheritHandle = TRUE;
    const DWORD access =
        standardHandle == STD_INPUT_HANDLE ? GENERIC_READ : GENERIC_WRITE;
    return CreateFileW(L"NUL", access, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       &attributes, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                       nullptr);
}

bool prepareChildStartup(ChildStartup& startup, DWORD& error) {
    startup.info.StartupInfo.cb = sizeof(STARTUPINFOW);
    GetStartupInfoW(&startup.info.StartupInfo);
    startup.info.StartupInfo.lpReserved = nullptr;
    startup.info.StartupInfo.cbReserved2 = 0;
    startup.info.StartupInfo.lpReserved2 = nullptr;

    std::array<HANDLE, StandardHandleIds.size()> standardHandles{};
    bool hasStandardHandle = false;
    for (std::size_t index = 0; index < StandardHandleIds.size(); ++index) {
        standardHandles[index] = GetStdHandle(StandardHandleIds[index]);
        hasStandardHandle =
            hasStandardHandle || usableHandle(standardHandles[index]);
    }

    if (!hasStandardHandle) {
        if ((startup.info.StartupInfo.dwFlags & STARTF_USESTDHANDLES) != 0) {
            startup.info.StartupInfo.dwFlags &= ~STARTF_USESTDHANDLES;
            startup.info.StartupInfo.hStdInput = nullptr;
            startup.info.StartupInfo.hStdOutput = nullptr;
            startup.info.StartupInfo.hStdError = nullptr;
        }
        startup.info.StartupInfo.cb = sizeof(STARTUPINFOW);
        return true;
    }

    const HANDLE process = GetCurrentProcess();
    for (std::size_t index = 0; index < standardHandles.size(); ++index) {
        if (usableHandle(standardHandles[index])) {
            if (!DuplicateHandle(process, standardHandles[index], process,
                                 &startup.inheritedHandles[index], 0, TRUE,
                                 DUPLICATE_SAME_ACCESS)) {
                error = GetLastError();
                return false;
            }
            continue;
        }
        startup.inheritedHandles[index] =
            createNullHandle(StandardHandleIds[index]);
        if (!usableHandle(startup.inheritedHandles[index])) {
            error = GetLastError();
            startup.inheritedHandles[index] = nullptr;
            return false;
        }
    }

    startup.info.StartupInfo.dwFlags &= ~STARTF_USEHOTKEY;
    startup.info.StartupInfo.dwFlags |= STARTF_USESTDHANDLES;
    startup.info.StartupInfo.hStdInput = startup.inheritedHandles[0];
    startup.info.StartupInfo.hStdOutput = startup.inheritedHandles[1];
    startup.info.StartupInfo.hStdError = startup.inheritedHandles[2];

    SIZE_T attributeSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attributeSize);
    if (attributeSize == 0) {
        error = GetLastError();
        if (error == ERROR_SUCCESS) {
            error = ERROR_INVALID_DATA;
        }
        return false;
    }
    startup.attributeStorage = HeapAlloc(GetProcessHeap(), 0, attributeSize);
    if (startup.attributeStorage == nullptr) {
        error = ERROR_NOT_ENOUGH_MEMORY;
        return false;
    }
    auto* attributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(
        startup.attributeStorage);
    if (!InitializeProcThreadAttributeList(attributeList, 1, 0,
                                           &attributeSize)) {
        error = GetLastError();
        return false;
    }
    startup.info.lpAttributeList = attributeList;
    if (!UpdateProcThreadAttribute(
            attributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
            startup.inheritedHandles.data(),
            startup.inheritedHandles.size() * sizeof(HANDLE), nullptr,
            nullptr)) {
        error = GetLastError();
        return false;
    }
    startup.info.StartupInfo.cb = sizeof(STARTUPINFOEXW);
    startup.inheritHandles = TRUE;
    startup.creationFlags = EXTENDED_STARTUPINFO_PRESENT;
    return true;
}

std::string wideToUtf8(const wchar_t* value) {
    if (value == nullptr || value[0] == L'\0') {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0,
                                         nullptr, nullptr);
    if (size <= 1) {
        return {};
    }
    std::string result(static_cast<std::size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value, -1, result.data(), size, nullptr,
                        nullptr);
    return result;
}

std::vector<std::string> parseArgumentsUtf8(const wchar_t* rawArguments) {
    std::vector<std::string> result;
    if (rawArguments == nullptr || rawArguments[0] == L'\0') {
        return result;
    }
    std::wstring syntheticCommand = L"Ludork.exe ";
    syntheticCommand += rawArguments;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(syntheticCommand.c_str(), &argc);
    if (argv == nullptr) {
        return result;
    }
    for (int index = 1; index < argc; ++index) {
        result.push_back(wideToUtf8(argv[index]));
    }
    LocalFree(argv);
    return result;
}

std::wstring quoteArgument(const std::wstring& value) {
    std::wstring quoted = L"\"";
    std::size_t backslashes = 0;
    for (const wchar_t ch : value) {
        if (ch == L'\\') {
            ++backslashes;
        } else if (ch == L'"') {
            quoted.append(backslashes * 2 + 1, L'\\');
            quoted.push_back(L'"');
            backslashes = 0;
        } else {
            if (backslashes > 0) {
                quoted.append(backslashes, L'\\');
                backslashes = 0;
            }
            quoted.push_back(ch);
        }
    }
    if (backslashes > 0) {
        quoted.append(backslashes * 2, L'\\');
    }
    quoted.push_back(L'"');
    return quoted;
}

void spawnCrashReporter(const std::wstring& executable,
                        const std::wstring& workingDirectory,
                        const std::filesystem::path& sessionPath,
                        const DWORD childPid, const DWORD exitCode) {
    std::wstring commandLine = quoteArgument(executable);
    commandLine += L" --crash-report --session ";
    commandLine += quoteArgument(sessionPath.wstring());
    commandLine += L" --pid ";
    commandLine += std::to_wstring(childPid);
    commandLine += L" --exit-code ";
    commandLine += std::to_wstring(exitCode);

    STARTUPINFOW startupInfo{};
    startupInfo.cb = sizeof(startupInfo);
    PROCESS_INFORMATION processInfo{};
    if (CreateProcessW(executable.c_str(), commandLine.data(), nullptr, nullptr,
                       FALSE, 0, nullptr, workingDirectory.c_str(),
                       &startupInfo, &processInfo)) {
        CloseHandle(processInfo.hThread);
        CloseHandle(processInfo.hProcess);
    }
}

}  // namespace

int runWindowsLauncher(const wchar_t* rawArguments) {
    std::wstring launcherPath;
    if (!executablePath(launcherPath)) {
        return reportError(L"Resolve launcher path", GetLastError());
    }

    const std::size_t separator = launcherPath.find_last_of(L"\\/");
    if (separator == std::wstring::npos) {
        return reportError(L"Resolve launcher directory", ERROR_BAD_PATHNAME);
    }
    const std::wstring launcherDirectory =
        launcherPath.substr(0, separator + 1);
    const std::wstring executable = launcherDirectory + L"Binaries\\Ludork.exe";

    std::wstring commandLine = L"\"" + executable + L"\"";
    if (rawArguments != nullptr && rawArguments[0] != L'\0') {
        commandLine += L" ";
        commandLine += rawArguments;
    }

    const std::vector<std::string> parsedArguments =
        parseArgumentsUtf8(rawArguments);
    const bool monitorCrash = !shouldBypassCrashMonitor(parsedArguments);
    std::filesystem::path sessionPath;
    if (monitorCrash) {
        const std::string token = std::to_string(GetCurrentProcessId()) + "-" +
                                  std::to_string(GetTickCount64());
        sessionPath = buildSessionFilePath(token);
        if (!sessionPath.empty()) {
            SetEnvironmentVariableW(L"LUDORK_CRASH_SESSION",
                                    sessionPath.c_str());
            SetEnvironmentVariableW(L"LUDORK_LAUNCHER_MANAGED", L"1");
        }
    }

    ChildStartup startup;
    DWORD startupError = ERROR_SUCCESS;
    if (!prepareChildStartup(startup, startupError)) {
        SetEnvironmentVariableW(L"LUDORK_CRASH_SESSION", nullptr);
        SetEnvironmentVariableW(L"LUDORK_LAUNCHER_MANAGED", nullptr);
        return reportError(L"Prepare standard handle forwarding", startupError);
    }

    PROCESS_INFORMATION processInfo{};
    const BOOL started = CreateProcessW(
        executable.c_str(), commandLine.data(), nullptr, nullptr,
        startup.inheritHandles, startup.creationFlags, nullptr,
        launcherDirectory.c_str(), &startup.info.StartupInfo, &processInfo);
    const DWORD startError = started ? ERROR_SUCCESS : GetLastError();
    startup.release();
    if (monitorCrash) {
        SetEnvironmentVariableW(L"LUDORK_CRASH_SESSION", nullptr);
        SetEnvironmentVariableW(L"LUDORK_LAUNCHER_MANAGED", nullptr);
    }
    if (!started) {
        return reportError(L"Start Binaries\\Ludork.exe", startError);
    }

    const DWORD childPid = processInfo.dwProcessId;
    CloseHandle(processInfo.hThread);
    const DWORD waitResult =
        WaitForSingleObject(processInfo.hProcess, INFINITE);
    if (waitResult == WAIT_FAILED) {
        const DWORD error = GetLastError();
        CloseHandle(processInfo.hProcess);
        return reportError(L"Wait for Binaries\\Ludork.exe", error);
    }

    DWORD exitCode = 1;
    if (!GetExitCodeProcess(processInfo.hProcess, &exitCode)) {
        const DWORD error = GetLastError();
        CloseHandle(processInfo.hProcess);
        return reportError(L"Read Binaries\\Ludork.exe exit code", error);
    }
    CloseHandle(processInfo.hProcess);

    if (monitorCrash && !sessionPath.empty()) {
        const SessionStatus status = readSessionStatus(sessionPath);
        if (shouldShowCrashReport(status, true,
                                  static_cast<std::uint32_t>(exitCode))) {
            spawnCrashReporter(executable, launcherDirectory, sessionPath,
                               childPid, exitCode);
        } else {
            removeSessionFile(sessionPath);
        }
    }

    return static_cast<int>(exitCode);
}

}  // namespace ludork::launcher
