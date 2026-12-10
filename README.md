# Ludork

English | [简体中文](README_zh_CN.md)

Ludork is a 2D RPG editor with visual map and data editing, Blueprint graphs, Lua scripting and a C++20 runtime.

This editor supports **v1.0 Game Runtime**.

## Platforms

### Editor platforms

| Platform | Minimum system |
| --- | --- |
| Windows | Windows 10, x64 |
| macOS | macOS 13.3, Apple Silicon |

### Game export platforms

| Export target | Player requirements | Build on |
| --- | --- | --- |
| Windows | Windows 10 or later, x64 | Windows |
| macOS | macOS 13.3 or later, Apple Silicon | macOS |
| [Linux (AppImage)](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11#linux) | x86_64, desktop OpenGL 3.2 Core, glibc compatible with the build distribution | Windows with a usable x86_64 WSL2 distribution |
| iOS | iOS 16.3 or later, arm64 | macOS |
| HarmonyOS | HarmonyOS 6.0.2 / API 22, arm64-v8a | macOS |
| Android | Android 7.0 / API 24 or later, arm64-v8a | Windows or macOS |
| Web (WebGL 2) | Browser with WebGL 2 and WebAssembly support | Windows or macOS |

Windows and macOS desktop games can use either project template. Linux, mobile and Web exports require **C++ Source** and the target platform's build tools. See [platform setup and packaging](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11).

## Get started

1. Download and install the package for your system from [GitHub Releases](https://github.com/JasonLeon01/Ludork/releases). Release packages include the .NET runtime.
2. Choose **Standalone** for Lua, Blueprint and asset editing, or **C++ Source** for native development or packaging Linux and mobile games. Enable **FFmpeg** if you need video playback. Select **Empty** to start with a stationary player on a blank map, or **Magic Tower** for the playable tower sample.
3. For C++ Source, run **Construct** first. Run **Export**, then **Play**.
4. Before distribution, replace the default `APP_NAME` in `Scripts/Entry.lua`, then use **File → Pack Project**.

Project creation uses local templates when available and downloads missing ones from the matching release. A valid cached archive can be reused offline.

| Guide | Covers |
| --- | --- |
| [First project](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=01%2F01) | Create, export and run |
| [Project templates](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=01%2F02) | Standalone, C++ Source and FFmpeg |
| [Workspace and IDEs](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F01) | Editor workspace and opening projects in an IDE |
| [Run, debug and package](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11) | Desktop/mobile output and signing |
| [Native development](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=04%2F01) | Toolchains, modules and bindings |
| [Editor plug-ins](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=05%2F01) | Installation and management |

Editor plug-ins run with your full user permissions. Install only trusted source and publishers.

## Build from source

Requires .NET 9 SDK, Python 3.12 and CMake 3.21 or newer, plus Visual Studio 2022/MSVC x64 on Windows or Xcode Command Line Tools on Apple Silicon macOS.

Windows:

```bat
tools\init.bat
dotnet run --project Ludork.csproj
```

macOS:

```sh
./tools/init.sh
dotnet run --project Ludork.csproj
```

Initialisation prepares dependencies and the editor preview host. Build the Game project separately with `.tools\Toolchain\ludork-build.exe native-build Game Debug` or `./.tools/Toolchain/ludork-build native-build Game Debug`.

See the [tool reference](https://github.com/JasonLeon01/Ludork/blob/main/tools/README.md) for build commands, CI packages and documentation maintenance.

## Documentation and support

- [Website](https://jasonleon01.github.io/Ludork/?lang=en_GB) · [Documentation](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB)
- [GitHub Issues](https://github.com/JasonLeon01/Ludork/issues): include the editor version, OS, template, reproduction steps and relevant Console output.

## Licence and assets

Ludork uses the [Zlib License](LICENSE.md), including commercial use. Dependencies and assets retain their own terms; see [Third-Party Notices](https://jasonleon01.github.io/Ludork/notices/?lang=en_GB&version=1.0) and the [licence-text index](Licenses/README.md). Preserve applicable notices and licence texts when distributing your game; packaging does not verify their legal completeness.

The Game project's sample music is restricted to personal, non-commercial use under its supplied Suno Free Tier terms, which do not establish raw-track redistribution rights. Remove or replace it, or obtain express redistribution rights, before publishing a package containing it. The bundled font retains its supplied terms.
