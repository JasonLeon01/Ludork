import argparse
import fnmatch
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ENVIRONMENT_INPUTS = (
    "Toolchain/*",
    "requirements.txt",
    "versions.conf",
    "tools/toolchain_entrypoints/*",
    "tools/setup_python.*",
    "tools/build_toolchain_bundle.py",
    "tools/init.sh", "tools/init.bat", "tools/luasf/*",
    "tools/init_gnu_make.*",
    "tools/lua_compiler/*",
    "tools/common.sh",
)
NATIVE_INPUTS = (
    "Game/Engine/*",
    "Game/Application/*",
    "Game/CMakeLists.txt",
    "Game/Main.*",
    "Game/Assets/System/icon.ico",
    "tools/build_standalone.*",
    "tools/runtime_formats/*",
)
MANAGED_INPUTS = (
    "*.cs",
    "*.axaml",
    "*.paml",
    "*.resx",
    "*.csproj",
    "*.props",
    "*.targets",
    "*.ruleset",
    "*.editorconfig",
    "*.manifest",
    "Editor/Assets/*",
    "tools/build_toolchain.py",
    "*NuGet.Config",
    "*nuget.config",
    "packages.lock.json",
    "*/packages.lock.json",
    "packages.windows.lock.json",
    "*/packages.windows.lock.json",
    "versions.conf",
    "Game/Engine/Source/Core/include/EngineState.hpp",
    "Toolchain/engine_constants.py",
    "Toolchain/packaging_constants.py",
    "Toolchain/project_tool_constants.py",
)


COMMON_INPUTS = (
    ".github/workflows/*", ".github/scripts/*", "Toolchain/*",
    "requirements.txt", "tools/setup_python.*", "tools/build_toolchain_bundle.py",
    "tools/toolchain_entrypoints/*", "tools/common.sh",
)
SCRIPT_INPUTS = (
    "GameTemplates/*", "Editor/Assets/GameTemplates/*", "tools/create_game_templates_local.py",
    "Game/Scripts/*", "Game/.emmyrc.json", "Game/.emmyrc.lua", "Game/.luarc.json",
    "Game/Data/UI/*", "Game/Data/Locale/*", "Plugins/OfficialLocaleTools/*",
    "Game/Data/General/*", "Game/Data/Animations/*", "Game/Data/Particles/*",
    "Game/Data/Blueprints/*", "Game/Data/CommonFunctions/*",
    "Game/Data/Materials/*", "Game/Data/DefaultMaterial.json",
    "Game/Engine/Source/Core/src/Graphics/Materials/*", "Game/Engine/Source/Core/include/Graphics/Materials/*",
    "Game/Engine/Shaders/Material/*",
    "Game/Engine/PreviewHost/*", "Editor/Services/PreviewRuntimeService.cs",
    "Editor/Services/MaterialExport.cs", "Editor/Services/MaterialAssetSchema.cs",
    "Editor/Services/BlueprintLuaCompiler/*", "Editor/Services/BlueprintExport.cs",
    "Editor/Services/EmbeddedContent.cs", "Editor/Services/BlueprintNodeDefinitionCatalog.cs",
    "Editor/Services/BlueprintValidation*.cs", "Editor/Services/BlueprintClassResolver.cs",
    "Editor/Services/LuaMetadata*", "Editor/Models/BlueprintGraphNodeDefinition.cs",
    "Editor/Services/GeneralEnumService.cs", "Editor/Services/GeneralDataExport.cs",
    "Editor/Services/ProjectEnumCatalog.cs", "Editor/Services/ProjectExportService.cs", "Program.cs",
)
INSTALLER_INPUTS = (
    "tools/installer/*",
    "versions.conf", "LICENSE.md", "Editor/Assets/icon.ico", "Editor/Assets/project-icon.ico",
)


def matches(path: str, patterns: tuple[str, ...]) -> bool:
    return any(fnmatch.fnmatchcase(path, pattern) for pattern in patterns)


def classify(paths: list[str]) -> dict[str, bool]:
    common = any(matches(path, COMMON_INPUTS) for path in paths)
    engine = common or any(matches(path, ENVIRONMENT_INPUTS + NATIVE_INPUTS) for path in paths)
    editor = common or any(matches(path, MANAGED_INPUTS + ("Editor/*", "Locale/*", "plugins.json")) for path in paths)
    scripts = common or any(matches(path, SCRIPT_INPUTS) for path in paths)
    package = engine or scripts
    return {
        "engine": engine,
        "editor": editor,
        "scripts": scripts,
        "package": package,
        "export_editor": editor and not package,
        "installer": common or any(matches(path, INSTALLER_INPUTS) for path in paths),
        "server": common or any(matches(path, ("Game/Server/*", "Game/Scripts/Common/*", "GameTemplates/*/Server/*",
                                               "GameTemplates/*/Scripts/Common/*", "tools/build_toolchain.py", "versions.conf"))
                                for path in paths),
    }


def changed_paths(base: str, head: str) -> list[str]:
    ancestor = subprocess.check_output(["git", "merge-base", base, head], text=True).strip()
    raw = subprocess.check_output(["git", "diff", "--name-only", "--no-renames", "-z", ancestor, head, "--"])
    return [path.decode("utf-8") for path in raw.split(b"\0") if path]


def validate_results(needs: dict) -> None:
    if needs["global_functions"]["result"] != "success":
        raise ValueError("GlobalFunctions ownership check did not succeed")
    if needs["changes"]["result"] != "success":
        raise ValueError("Change detection did not succeed")
    flags = needs["changes"]["outputs"]
    flag_names = ("engine", "editor", "scripts", "package", "export_editor", "installer", "server")
    if any(flags.get(name) not in ("true", "false") for name in flag_names):
        raise ValueError("Change detection outputs are missing or invalid")
    package = flags["package"] == "true"
    export_any = package or flags["export_editor"] == "true"
    expected = {
        "export_windows": export_any,
        "export_macos": export_any,
        "gameplay": package,
        "game_packages": export_any,
        "editor": flags["editor"] == "true",
        "scripts": package,
        "installer": flags["installer"] == "true",
        "server": flags["server"] == "true",
    }
    for job, required in expected.items():
        result = needs[job]["result"]
        if result != ("success" if required else "skipped"):
            raise ValueError(f"{job}: expected {'success' if required else 'skipped'}, received {result}")


def tool(root: Path, name: str) -> Path:
    return root / ".tools/Toolchain" / (name + (".exe" if os.name == "nt" else ""))


def prepare_scripts(root: Path, templates: Path, only: str | None = None) -> None:
    sample_entry = [str(tool(root, "ludork-build")), "sample-entry", str(root / "Game")]
    subprocess.run(sample_entry, check=True)
    files = subprocess.check_output([str(tool(root, "ludork-pack")), "content", "list", "native-lua-files"], text=True).splitlines()
    if not files:
        raise ValueError("Native Lua file manifest is empty")
    for name in files:
        destination = root / "Game/Scripts" / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(templates / "Cpp/Scripts" / name, destination)
    directories = subprocess.check_output(
        [str(tool(root, "ludork-pack")), "content", "list", "native-enum-directories"], text=True,
    ).splitlines()
    for name in directories:
        shutil.copytree(templates / "Cpp/Scripts" / name, root / "Game/Scripts" / name, dirs_exist_ok=True)
    command = [sys.executable, str(root / "tools/create_game_templates_local.py")]
    if only:
        command.append(only)
    subprocess.run(command, cwd=root, check=True)


def main() -> None:
    parser = argparse.ArgumentParser()
    commands = parser.add_subparsers(dest="command", required=True)
    changes = commands.add_parser("changes")
    changes.add_argument("base")
    changes.add_argument("head")
    commands.add_parser("gate")
    prepare = commands.add_parser("prepare-scripts")
    prepare.add_argument("templates", type=Path)
    args = parser.parse_args()
    if args.command == "changes":
        flags = classify(changed_paths(args.base, args.head))
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
            for name, value in flags.items():
                output.write(f"{name}={str(value).lower()}\n")
        print(json.dumps(flags))
    elif args.command == "gate":
        validate_results(json.loads(os.environ["VALIDATION_NEEDS"]))
        print("All required PR validations succeeded")
    else:
        prepare_scripts(Path(__file__).resolve().parents[2], args.templates.resolve())


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
