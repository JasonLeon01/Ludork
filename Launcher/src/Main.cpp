#include "PlatformLaunch.hpp"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR arguments, int) {
    return ludork::launcher::runWindowsLauncher(arguments);
}
#else
int main(int argc, char** argv) {
    return ludork::launcher::runPosixLauncher(argc, argv);
}
#endif
