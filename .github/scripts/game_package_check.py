import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from Toolchain.editor_protocols import PROFILER
from Toolchain.file_workers import process_worker_count
from Toolchain.game_template import discover
from Toolchain.linux_wsl import resolve_wsl
from Toolchain.pack_error import PackError
from Toolchain.package_contents import is_editor_module_file
from Toolchain.preview import is_preview_development_file
from pr_validation import diff_paths

PROJECT = ROOT / ".GameTemplatesLocal/Empty"
DIST = ROOT / "obj/game-package-dist"
WINDOWS = os.name == "nt"
PACK_OPTIONS = ("--compile-lua", "--encrypt-data", "--use-ldpak")
PROFILER_PREFIX = PROFILER["ProfilerPrefix"].encode("ascii")
TARGETS = ("windows", "linux", "macos", "android", "web", "ios", "harmony")


def run(command: list[str], **keywords) -> None:
    print("+", " ".join(str(part) for part in command), flush=True)
    subprocess.run([str(part) for part in command], check=True, **keywords)


def system_tar() -> str:
    return str(Path(os.environ["SystemRoot"]) / "System32/tar.exe") if WINDOWS else "tar"


def restore(artifacts: Path, prefix: str, host: str, templates: Path) -> None:
    luac = ROOT / ".tools/Lua"
    luac.mkdir(parents=True, exist_ok=True)
    templates.mkdir(parents=True, exist_ok=True)
    if WINDOWS:
        with tarfile.open(artifacts / f"{prefix}{host}-native-environment.tar") as archive:
            archive.extractall(ROOT, filter="data")
        with tarfile.open(artifacts / f"{prefix}{host}-luac.tar") as archive:
            archive.extractall(luac, filter="data")
    else:
        run([system_tar(), "-xf", artifacts / f"{prefix}{host}-native-environment.tar", "-C", ROOT])
        run([system_tar(), "-xf", artifacts / f"{prefix}{host}-luac.tar", "-C", luac])
    run([system_tar(), "-xf", artifacts / f"{prefix}{host}-templates-plain.tar", "-C", templates])


def tool(role: str) -> list[str | Path]:
    return [ROOT / ".tools/Toolchain" / ("ludork-toolchain.exe" if WINDOWS else "ludork-toolchain"), role]


def prepare_scripts(templates: Path, editor: Path) -> None:
    sample_entry = [*tool("build"), "sample-entry", str(ROOT / "Game")]
    run(sample_entry)
    files = subprocess.check_output([*tool("pack"), "content", "list", "native-lua-files"], text=True).splitlines()
    if not files:
        raise ValueError("Native Lua file manifest is empty")
    for name in files:
        destination = ROOT / "Game/Scripts" / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(templates / "Cpp/Scripts" / name, destination)
    directories = subprocess.check_output(
        [*tool("pack"), "content", "list", "native-enum-directories"], text=True,
    ).splitlines()
    for name in directories:
        shutil.copytree(templates / "Cpp/Scripts" / name, ROOT / "Game/Scripts" / name, dirs_exist_ok=True)
    run([*tool("editor"), "editor-official-plugins", "prepare", "Plugins", editor], cwd=ROOT)


def export_project(project: Path, templates: Path, editor: Path, *, packaging: bool = False) -> None:
    run([sys.executable, ROOT / "tools/create_game_templates_local.py", "--", project.name], cwd=ROOT)
    configuration = project / "Main.proj"
    prepared = configuration.read_bytes()
    if packaging:
        settings = json.loads(prepared)
        settings["ffmpeg"] = False
        prepared = (json.dumps(settings, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
    run([*tool("build"), "preview", "copy", templates / "Standalone", project])
    try:
        shutil.copyfile(templates / "Standalone/Main.proj", configuration)
        run(["dotnet", "Ludork.dll", "--export-project", project], cwd=editor)
    finally:
        configuration.write_bytes(prepared)
    record = json.loads((project / "EditorCache/ProjectExport.json").read_text(encoding="utf-8-sig"))
    blueprints = record.get("snapshot", {}).get("blueprints", {}).get("outputs")
    materials = record.get("snapshot", {}).get("materials", {}).get("outputs", {})
    if not record.get("complete") or blueprints is None or "missing" in blueprints.values():
        raise ValueError(f"{project.name} project Blueprint export is incomplete")
    if not materials.get("Data/DefaultMaterial.json") or "missing" in materials.values():
        raise ValueError(f"{project.name} project material export is incomplete")
    if not packaging:
        for workbook in ("Data/Locale/Locale.xlsx", "Data/Locale/NodeLocale.xlsx", "Data/Locale/LabelLocale.xlsx"):
            if (project / workbook).is_file() and workbook not in record["snapshot"]["inputs"]:
                raise ValueError(f"Official Locale Tools did not export {workbook} in {project.name}")


def gameplay_projects(event: str) -> list[Path]:
    sources = discover(ROOT)
    if event == "push":
        before, after = os.environ["BEFORE_SHA"], os.environ["AFTER_SHA"]
        base = subprocess.run(["git", "cat-file", "-e", before])
        if base.returncode == 1:
            print(f"Push base {before} is unavailable. Checking all gameplay templates.", flush=True)
        else:
            base.check_returncode()
            changed = {path.split("/", 2)[1].upper() for path in diff_paths(before, after)
                       if path.startswith("GameTemplates/")}
            sources = {key: source for key, source in sources.items() if key in changed}
    return [PROJECT.parent / sources[key].name for key in sorted(sources)]


def check_scripts(templates: Path, editor: Path) -> None:
    event = os.environ["GITHUB_EVENT_NAME"]

    def check(project: Path) -> None:
        export_project(project, templates, editor)
        if event == "pull_request":
            registry = templates / "Standalone/EditorCache/UiPreview.registry.json"
            run([*tool("assets"), "ui-assets", "validate", project, "--registry", registry])
            run([*tool("check"), "impl-boundary-check", project])
        for workspace, prefix in ((project / "Server", "server-"), (project, "")):
            run(["emmylua_check", workspace, "--warnings-as-errors", "--output-format", "json",
                 "--output", f"emmylua-diagnostics-{prefix}{project.name}.json"])

    check(PROJECT)
    projects = gameplay_projects(event)
    print("Gameplay templates to check:", ", ".join(project.name for project in projects) or "none", flush=True)
    for project in projects:
        check(project)


def pack_command(target: str, output: Path, standalone: Path | None = None) -> tuple[list[str], list[str] | None, str]:
    pack = [str(part) for part in tool("pack")]
    options = ["--release" if standalone else "--dev", *PACK_OPTIONS]
    paths = [str(standalone or PROJECT), str(output)]
    if target == "windows":
        return (["cmd", "/c", str(ROOT / "tools/pack_project.bat"), *options, "--encrypt-shaders", *paths],
                None, "*.exe")
    if target == "macos":
        return (["sh", str(ROOT / "tools/pack_project.sh"), *options, "--encrypt-shaders", *paths],
                None, "*.app")
    names = {"linux": "linux-pack", "android": "android-pack", "web": "web-pack", "ios": "ios-pack", "harmony": "harmony-pack"}
    if target != "linux":
        options.append("--enable-virtual-joystick")
    if target in ("android", "harmony", "ios"):
        options.append("--enable-performance-monitor")
    if target == "web":
        options += ["--emsdk", os.environ["EMSDK"]]
        options.remove("--encrypt-data")
        options.remove("--use-ldpak")
    arguments = [*pack, names[target], *options]
    expected = {"linux": "*.AppImage", "android": "*.apk", "web": "*-webgl/index.html", "ios": "*-unsigned.ipa",
                "harmony": "*.hap"}[target]
    check = None if target == "linux" else arguments + ["--check", *paths]
    return arguments + paths, check, expected


def check_runtime_filename(path: Path) -> None:
    if is_editor_module_file(path.name) or is_preview_development_file(path.name):
        raise ValueError(f"Editor file in player package: {path}")


def check_runtime_binary(path: Path, runtime: bytes, *, standalone_host: bool = False) -> None:
    if PROFILER_PREFIX in runtime or b"LUDORK-PERF/" in runtime:
        raise ValueError(f"Unexpected performance monitor transport in {path}")
    if b"LUDORK_COMMAND_PORT" in runtime and not standalone_host:
        raise ValueError(f"Unexpected editor communication in {path}")


def check_desktop_runtime(target: str, output: Path, standalone: bool) -> None:
    if target == "windows":
        binaries, = output.glob("*/Binaries")
        executable = binaries / "Main.exe"
    else:
        binaries, = output.glob("*.app/Contents/Frameworks")
        executable = binaries.parent / "MacOS/Main"
    files = [executable]
    for path in binaries.iterdir():
        check_runtime_filename(path)
        if path.suffix.lower() in (".dll", ".so", ".dylib") and not path.is_symlink():
            files.append(path)

    def verify(path: Path) -> None:
        check_runtime_binary(path, path.read_bytes(), standalone_host=standalone and path == executable)

    with ThreadPoolExecutor(max_workers=min(len(files), process_worker_count())) as executor:
        for _ in executor.map(verify, files):
            pass


def check_linux_runtime(package: Path) -> None:
    wsl = resolve_wsl()
    with tempfile.TemporaryDirectory(dir=package.parent) as temporary:
        runtime = Path(temporary) / "runtime.tar"
        wsl.run(["sh", "-ec", """
            work=$(mktemp -d)
            trap 'rm -rf -- "$work"' EXIT
            cd "$work"
            install -m 755 -- "$1" Game.AppImage
            ./Game.AppImage --appimage-extract >/dev/null
            cd squashfs-root/usr/game
            test -x Main
            test -f Main
            test ! -L Main
            test -d Binaries
            test ! -L Binaries
            tar -cf "$2" -- Main Binaries
        """, "check-linux-player", wsl.path(package), wsl.path(runtime)])
        with tarfile.open(runtime, "r:") as archive:
            for member in archive:
                path = Path(member.name)
                check_runtime_filename(path)
                if member.isfile():
                    with archive.extractfile(member) as stream:
                        check_runtime_binary(path, stream.read())


def check_mobile_runtime(target: str, package: Path) -> None:
    with zipfile.ZipFile(package) as archive:
        if target == "ios":
            info, = (name for name in archive.namelist() if name.startswith("Payload/") and name.endswith(".app/Info.plist"))
            executable = info.removesuffix("Info.plist") + plistlib.loads(archive.read(info))["CFBundleExecutable"]
        else:
            executable = "lib/arm64-v8a/libludork.so" if target == "android" else "libs/arm64-v8a/libentry.so"
        runtime = archive.read(executable)
    identifier = json.loads((PROJECT / "Main.proj").read_bytes())["projectId"].lower().encode("ascii")
    if identifier not in runtime or b"LUDORK_COMMAND_PORT" in runtime or PROFILER_PREFIX in runtime:
        raise ValueError(f"Expected only device performance monitoring in {package}")


def package(target: str, standalone: Path | None = None) -> None:
    output = DIST / target
    shutil.rmtree(output, ignore_errors=True)
    output.mkdir(parents=True)
    command, check, expected = pack_command(target, output, standalone)
    if check is not None:
        run(check)
    run(command)
    matches = list(output.rglob(expected))
    if not matches:
        raise ValueError(f"{target} package output {expected} was not produced in {output}")
    if target in ("windows", "macos"):
        check_desktop_runtime(target, output, standalone is not None)
    elif target == "linux":
        check_linux_runtime(matches[0])
    elif target in ("android", "ios", "harmony"):
        check_mobile_runtime(target, matches[0])
    elif target == "web":
        wasm, = matches[0].parent.glob("Main.*.wasm")
        runtime = wasm.read_bytes()
        if b"LUDORK_COMMAND_PORT" in runtime or PROFILER_PREFIX in runtime or b"LUDORK-PERF/" in runtime:
            raise ValueError("Unexpected editor or performance monitoring code in WebGL player")
    for match in matches[:5]:
        print("Produced", match, flush=True)
    shutil.rmtree(output, ignore_errors=True)


def main() -> None:
    parser = argparse.ArgumentParser()
    commands = parser.add_subparsers(dest="command", required=True)
    restore_parser = commands.add_parser("restore")
    restore_parser.add_argument("host", choices=("windows", "macos"))
    restore_parser.add_argument("artifacts", type=Path)
    restore_parser.add_argument("templates", type=Path)
    restore_parser.add_argument("--prefix", default="")
    for command in ("prepare", "scripts"):
        prepare_parser = commands.add_parser(command)
        prepare_parser.add_argument("templates", type=Path)
        prepare_parser.add_argument("editor", type=Path)
        if command == "prepare":
            prepare_parser.add_argument("--target", choices=TARGETS)
    pack_parser = commands.add_parser("pack")
    pack_parser.add_argument("target", choices=TARGETS)
    args = parser.parse_args()
    if args.command == "restore":
        restore(args.artifacts.resolve(), args.prefix, args.host, args.templates.resolve())
    elif args.command == "pack":
        package(args.target)
    else:
        templates, editor = args.templates.resolve(), args.editor.resolve()
        prepare_scripts(templates, editor)
        if args.command == "prepare":
            export_project(PROJECT, templates, editor, packaging=True)
            if args.target in ("windows", "macos"):
                with tempfile.TemporaryDirectory(dir=ROOT / "obj") as temporary:
                    standalone = Path(temporary) / "Standalone"
                    shutil.copytree(templates / "Standalone", standalone, symlinks=True)
                    run([*tool("build"), "sample-entry", standalone])
                    run(["dotnet", "Ludork.dll", "--export-project", standalone], cwd=editor)
                    package(args.target, standalone)
        else:
            check_scripts(templates, editor)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, subprocess.CalledProcessError, OSError, PackError, tarfile.TarError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
