import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from Toolchain.game_template import discover
from pr_validation import diff_paths

PROJECT = ROOT / ".GameTemplatesLocal/Empty"
DIST = ROOT / "obj/game-package-dist"
WINDOWS = os.name == "nt"
PACK_OPTIONS = ("--dev", "--compile-lua", "--encrypt-data", "--use-ldpak")
MOBILE_OPTIONS = PACK_OPTIONS + ("--enable-virtual-joystick",)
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


def tool(name: str) -> Path:
    return ROOT / ".tools/Toolchain" / (name + (".exe" if WINDOWS else ""))


def prepare_scripts(templates: Path, editor: Path) -> None:
    sample_entry = [str(tool("ludork-build")), "sample-entry", str(ROOT / "Game")]
    run(sample_entry)
    files = subprocess.check_output([str(tool("ludork-pack")), "content", "list", "native-lua-files"], text=True).splitlines()
    if not files:
        raise ValueError("Native Lua file manifest is empty")
    for name in files:
        destination = ROOT / "Game/Scripts" / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(templates / "Cpp/Scripts" / name, destination)
    directories = subprocess.check_output(
        [str(tool("ludork-pack")), "content", "list", "native-enum-directories"], text=True,
    ).splitlines()
    for name in directories:
        shutil.copytree(templates / "Cpp/Scripts" / name, ROOT / "Game/Scripts" / name, dirs_exist_ok=True)
    run([tool("ludork-editor"), "editor-official-plugins", "prepare", "Plugins", editor], cwd=ROOT)


def export_project(project: Path, templates: Path, editor: Path, *, packaging: bool = False) -> None:
    run([sys.executable, ROOT / "tools/create_game_templates_local.py", "--", project.name], cwd=ROOT)
    configuration = project / "Main.proj"
    prepared = configuration.read_bytes()
    if packaging:
        settings = json.loads(prepared)
        settings["ffmpeg"] = False
        prepared = (json.dumps(settings, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
    run([tool("ludork-build"), "preview", "copy", templates / "Standalone", project])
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
        if before != "0" * 40:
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
            run([tool("ludork-assets"), "ui-assets", "validate", project, "--registry", registry])
            run([tool("ludork-check"), "impl-boundary-check", project])
        for workspace, prefix in ((project / "Server", "server-"), (project, "")):
            run(["emmylua_check", workspace, "--warnings-as-errors", "--output-format", "json",
                 "--output", f"emmylua-diagnostics-{prefix}{project.name}.json"])

    check(PROJECT)
    projects = gameplay_projects(event)
    print("Gameplay templates to check:", ", ".join(project.name for project in projects) or "none", flush=True)
    for project in projects:
        check(project)


def pack_command(target: str, output: Path) -> tuple[list[str], list[str] | None, str]:
    pack = str(tool("ludork-pack"))
    if target == "windows":
        return (["cmd", "/c", str(ROOT / "tools/pack_project.bat"), *PACK_OPTIONS, "--encrypt-shaders", str(PROJECT), str(output)],
                None, "*.exe")
    if target == "macos":
        return (["sh", str(ROOT / "tools/pack_project.sh"), *PACK_OPTIONS, "--encrypt-shaders", str(PROJECT), str(output)],
                None, "*.app")
    names = {"linux": "linux-pack", "android": "android-pack", "web": "web-pack", "ios": "ios-pack", "harmony": "harmony-pack"}
    options = list(PACK_OPTIONS if target == "linux" else MOBILE_OPTIONS)
    if target == "web":
        options += ["--emsdk", os.environ["EMSDK"]]
        options.remove("--encrypt-data")
        options.remove("--use-ldpak")
    arguments = [pack, names[target], *options]
    expected = {"linux": "*.AppImage", "android": "*.apk", "web": "*-webgl/index.html", "ios": "*-unsigned.ipa",
                "harmony": "*.hap"}[target]
    paths = [str(PROJECT), str(output)]
    check = None if target == "linux" else arguments + ["--check", *paths]
    return arguments + paths, check, expected


def package(target: str) -> None:
    output = DIST / target
    shutil.rmtree(output, ignore_errors=True)
    output.mkdir(parents=True)
    command, check, expected = pack_command(target, output)
    if check is not None:
        run(check)
    run(command)
    matches = list(output.rglob(expected))
    if not matches:
        raise ValueError(f"{target} package output {expected} was not produced in {output}")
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
        else:
            check_scripts(templates, editor)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, subprocess.CalledProcessError, OSError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
