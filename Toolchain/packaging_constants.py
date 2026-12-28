from __future__ import annotations

import re

from .resource_constants import RUNTIME_SETTINGS_FILES


EXIT_TOOLCHAIN = 20
EXIT_DEVICE = 21
EXIT_SIGNING = 22
EXIT_PROJECT = 23
EDITOR_CACHE_DIRECTORY = "EditorCache"
PACKAGE_CACHE_DIRECTORIES = (EDITOR_CACHE_DIRECTORY, "Cache")
IDE_DIRECTORIES = (".vs", ".idea")
PROJECT_METADATA_DIRECTORIES = (".git", *IDE_DIRECTORIES)
NATIVE_BUILD_DIRECTORIES = ("build", "bin", "Intermediate")
GAME_BUILD_TOOL_FILES = ("LudorkNativeStubDump", "LudorkNativeStubDump.exe")
EDITOR_MODULE_NAMES = ("LudorkEditorBridge", "LudorkLiveDebug")
EDITOR_MODULE_LIBRARIES = {
    platform: tuple(name + suffix for name in EDITOR_MODULE_NAMES)
    for platform, suffix in (("win32", ".dll"), ("darwin", ".so"), ("linux", ".so"))
}
COMPILE_LUA_DIRECTORIES_ENVIRONMENT = "LUDORK_PACK_COMPILE_LUA_DIRECTORIES"
PROCESSOR_COUNT_ENVIRONMENT = "LUDORK_PACK_PROCESSOR_COUNT"
EXCLUDED_FILES_ENVIRONMENT = "LUDORK_PACK_EXCLUDED_FILES"
TEMPLATE_TOKEN_PATTERN = re.compile(r"__LUDORK_[A-Z0-9_]+__")
FILE_BUFFER_SIZE = 1024 * 1024
RUNTIME_LEGAL_FILES = (
    "LICENSE.md",
    "THIRD_PARTY_NOTICES.md",
    "THIRD_PARTY_NOTICES_zh_CN.md",
)
MOBILE_PROJECT_DIRECTORIES = (
    "Assets", "Engine/Source", "Engine/Runtime", "Data", "Application",
    "Engine/ThirdParty/LuaSF", "Engine/ThirdParty/lua-cjson", "Scripts",
    "Engine/Standard", "Engine/ThirdParty/zlib", "Engine/ThirdParty/IXWebSocket",
    "Engine/ThirdParty/SFML", "Engine/ThirdParty/LuaGlue", "Engine/ThirdParty/Lua",
)
CPP_TEMPLATE_NAMES = ("Cpp", "Cpp-ffmpeg")
STANDALONE_TEMPLATE_NAMES = ("Standalone", "Standalone-ffmpeg")
TEMPLATE_NAMES = CPP_TEMPLATE_NAMES + STANDALONE_TEMPLATE_NAMES
PLAIN_TEMPLATE_NAMES = (CPP_TEMPLATE_NAMES[0], STANDALONE_TEMPLATE_NAMES[0])
FFMPEG_TEMPLATE_NAMES = (CPP_TEMPLATE_NAMES[1], STANDALONE_TEMPLATE_NAMES[1])
SERVER_COMMON_LINK = "Server/lua/Common"
SERVER_COMMON_TARGET = "../../Scripts/Common"
SERVER_PROTOCOL_SOURCE = "backend/net-protocol.generated.ts"
SERVER_TEMPLATE_REQUIRED_FILES = (
    ".emmyrc.json", ".gitignore", "README.md", "package.json", "package-lock.json",
    "tsconfig.json", "tsconfig.build.json", "deploy.bat", "deploy.sh",
    "backend/main.ts", "frontend/index.html", "frontend/vite.config.ts", "frontend/src/main.tsx",
    "lua/Main.lua", "lua/Framework/Net.lua", "third-party/README.md",
    "tools/build.mjs", "tools/common.mjs", "tools/deploy.mjs", "tools/project.mjs", "tools/start.mjs",
)
SERVER_TEMPLATE_EXCLUDED_NAMES = (
    "node_modules", "data", "config", "projects", "logs", "dist", "coverage", ".vite", ".env",
)
NATIVE_LUA_FILES = (
    "stub/Engine.d.lua", "stub/GlobalCore.d.lua", "stub/GlobalFunctions.d.lua",
    "stub/LuaSF.d.lua", "Engine_meta.lua", "GlobalCore_meta.lua", "GlobalFunctions_meta.lua",
)
NATIVE_ENUM_DIRECTORIES = tuple(
    "Enums/" + module
    for module in ("Engine", "GlobalCore", "GlobalFunctions", "sf")
)
