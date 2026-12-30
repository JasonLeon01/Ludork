#include "PlatformLaunch.hpp"

#include "SessionState.hpp"

#include <crt_externs.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <sys/event.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace ludork::launcher {

namespace {

bool resolveSelfExecutable(std::filesystem::path& result) {
    std::uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    if (size == 0) {
        return false;
    }
    std::vector<char> rawPath(size);
    if (_NSGetExecutablePath(rawPath.data(), &size) != 0) {
        return false;
    }
    char resolved[PATH_MAX];
    if (realpath(rawPath.data(), resolved) != nullptr) {
        result = std::filesystem::path(resolved);
        return true;
    }
    result = std::filesystem::path(rawPath.data());
    return true;
}

void writeReadySignal(const int readyFd) {
    if (readyFd < 0) {
        return;
    }
    const char marker = '1';
    while (write(readyFd, &marker, 1) < 0 && errno == EINTR) {}
    close(readyFd);
}

void spawnCrashReporter(const std::filesystem::path& editorPath,
                        const std::filesystem::path& sessionPath,
                        const pid_t targetPid) {
    unsetenv("LUDORK_CRASH_SESSION");
    unsetenv("LUDORK_LAUNCHER_MANAGED");

    const std::string editorString = editorPath.string();
    const std::string sessionString = sessionPath.string();
    const std::string pidString =
        std::to_string(static_cast<long long>(targetPid));
    std::string flagReport = "--crash-report";
    std::string flagSession = "--session";
    std::string flagPid = "--pid";

    std::vector<char*> argv{
        const_cast<char*>(editorString.c_str()),
        flagReport.data(),
        flagSession.data(),
        const_cast<char*>(sessionString.c_str()),
        flagPid.data(),
        const_cast<char*>(pidString.c_str()),
        nullptr,
    };

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null",
                                     O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null",
                                     O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null",
                                     O_WRONLY, 0);

    pid_t childPid = 0;
    (void)posix_spawn(&childPid, editorString.c_str(), &actions, nullptr,
                      argv.data(), *_NSGetEnviron());
    posix_spawn_file_actions_destroy(&actions);
}

int runWatchEditor(int argc, char** argv) {
    pid_t targetPid = 0;
    std::filesystem::path sessionPath;
    std::filesystem::path editorPath;
    int readyFd = -1;

    for (int index = 2; index + 1 < argc; index += 2) {
        const std::string flag = argv[index];
        const char* value = argv[index + 1];
        if (flag == "--pid") {
            targetPid = static_cast<pid_t>(std::strtoll(value, nullptr, 10));
        } else if (flag == "--session") {
            sessionPath = value;
        } else if (flag == "--editor") {
            editorPath = value;
        } else if (flag == "--ready-fd") {
            readyFd = static_cast<int>(std::strtol(value, nullptr, 10));
        }
    }

    if (targetPid <= 0 || sessionPath.empty() || editorPath.empty()) {
        writeReadySignal(readyFd);
        return 1;
    }

    const int kq = kqueue();
    if (kq < 0) {
        writeReadySignal(readyFd);
        return 1;
    }

    struct kevent change{};
    EV_SET(&change, static_cast<uintptr_t>(targetPid), EVFILT_PROC,
           EV_ADD | EV_ENABLE | EV_ONESHOT, NOTE_EXIT, 0, nullptr);

    const int registerResult = kevent(kq, &change, 1, nullptr, 0, nullptr);
    const int registerError = errno;
    writeReadySignal(readyFd);

    if (registerResult == 0) {
        struct kevent event{};
        while (true) {
            const int waitResult = kevent(kq, nullptr, 0, &event, 1, nullptr);
            if (waitResult < 0 && errno == EINTR) {
                continue;
            }
            break;
        }
    } else if (registerError != ESRCH) {
        close(kq);
        return 1;
    }
    close(kq);

    const SessionStatus status = readSessionStatus(sessionPath);
    if (shouldShowCrashReport(status, false, 0)) {
        spawnCrashReporter(editorPath, sessionPath, targetPid);
    } else {
        removeSessionFile(sessionPath);
    }
    return 0;
}

void startDetachedWatcher(const std::filesystem::path& selfPath,
                          const std::filesystem::path& editorPath,
                          const std::filesystem::path& sessionPath,
                          const pid_t targetPid) {
    int readyPipe[2]{-1, -1};
    if (pipe(readyPipe) != 0) {
        return;
    }
    fcntl(readyPipe[0], F_SETFD, FD_CLOEXEC);

    const pid_t firstChild = fork();
    if (firstChild < 0) {
        close(readyPipe[0]);
        close(readyPipe[1]);
        return;
    }

    if (firstChild == 0) {
        close(readyPipe[0]);
        (void)setsid();
        const pid_t watcherPid = fork();
        if (watcherPid != 0) {
            close(readyPipe[1]);
            _exit(0);
        }

        int writeFd = readyPipe[1];
        if (writeFd <= STDERR_FILENO) {
            const int relocated = fcntl(writeFd, F_DUPFD, 3);
            if (relocated >= 0) {
                close(writeFd);
                writeFd = relocated;
            }
        }

        const int devNull = open("/dev/null", O_RDWR);
        if (devNull >= 0) {
            dup2(devNull, STDIN_FILENO);
            dup2(devNull, STDOUT_FILENO);
            dup2(devNull, STDERR_FILENO);
            if (devNull > STDERR_FILENO) {
                close(devNull);
            }
        }

        const std::string selfString = selfPath.string();
        const std::string editorString = editorPath.string();
        const std::string sessionString = sessionPath.string();
        const std::string pidString =
            std::to_string(static_cast<long long>(targetPid));
        const std::string readyFdString = std::to_string(writeFd);
        std::string flagWatch = "--watch-editor";
        std::string flagPid = "--pid";
        std::string flagSession = "--session";
        std::string flagEditor = "--editor";
        std::string flagReadyFd = "--ready-fd";

        std::vector<char*> watcherArgv{
            const_cast<char*>(selfString.c_str()),
            flagWatch.data(),
            flagPid.data(),
            const_cast<char*>(pidString.c_str()),
            flagSession.data(),
            const_cast<char*>(sessionString.c_str()),
            flagEditor.data(),
            const_cast<char*>(editorString.c_str()),
            flagReadyFd.data(),
            const_cast<char*>(readyFdString.c_str()),
            nullptr,
        };
        execv(selfString.c_str(), watcherArgv.data());
        _exit(127);
    }

    close(readyPipe[1]);
    int childStatus = 0;
    while (waitpid(firstChild, &childStatus, 0) < 0 && errno == EINTR) {}
    char marker = 0;
    while (read(readyPipe[0], &marker, 1) < 0 && errno == EINTR) {}
    close(readyPipe[0]);
}

}  // namespace

int runPosixLauncher(int argc, char** argv) {
    if (argc >= 2 && std::string_view(argv[1]) == "--watch-editor") {
        return runWatchEditor(argc, argv);
    }

    std::filesystem::path selfPath;
    if (!resolveSelfExecutable(selfPath)) {
        std::cerr << "Failed to resolve Ludork launcher path.\n";
        return 1;
    }

    const std::filesystem::path editorPath =
        selfPath.parent_path() / "LudorkEditor";
    const std::string editorString = editorPath.string();

    std::vector<std::string> arguments;
    arguments.reserve(argc > 1 ? static_cast<std::size_t>(argc - 1) : 0);
    for (int index = 1; index < argc; ++index) {
        arguments.emplace_back(argv[index]);
    }

    if (!shouldBypassCrashMonitor(arguments)) {
        const pid_t editorPid = getpid();
        const std::filesystem::path sessionPath = buildSessionFilePath(
            std::to_string(static_cast<long long>(editorPid)));
        if (!sessionPath.empty()) {
            setenv("LUDORK_CRASH_SESSION", sessionPath.c_str(), 1);
            setenv("LUDORK_LAUNCHER_MANAGED", "1", 1);
            startDetachedWatcher(selfPath, editorPath, sessionPath, editorPid);
        }
    }

    std::vector<char*> editorArgv;
    editorArgv.reserve(static_cast<std::size_t>(argc) + 1);
    editorArgv.push_back(const_cast<char*>(editorString.c_str()));
    for (int index = 1; index < argc; ++index) {
        editorArgv.push_back(argv[index]);
    }
    editorArgv.push_back(nullptr);

    execv(editorString.c_str(), editorArgv.data());
    std::cerr << "Failed to launch " << editorString << ": "
              << std::strerror(errno) << "\n";
    return 127;
}

}  // namespace ludork::launcher
