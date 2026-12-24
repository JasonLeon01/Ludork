import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pr_validation import prepare_scripts, tool

ROOT = Path(__file__).resolve().parents[2]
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


def prepare(templates: Path, editor: Path) -> None:
    prepare_scripts(ROOT, templates, "Empty")
    configuration = PROJECT / "Main.proj"
    original = configuration.read_bytes()
    settings = json.loads(original)
    settings["ffmpeg"] = False
    configuration.write_text(json.dumps(settings, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    prepared = configuration.read_bytes()
    run([tool(ROOT, "ludork-editor"), "editor-official-plugins", "prepare", "Plugins", editor], cwd=ROOT)
    run([tool(ROOT, "ludork-build"), "preview", "copy", templates / "Standalone", PROJECT])
    shutil.copyfile(templates / "Standalone/Main.proj", configuration)
    try:
        run(["dotnet", "Ludork.dll", "--export-project", PROJECT], cwd=editor)
    finally:
        configuration.write_bytes(prepared)
    record = json.loads((PROJECT / "EditorCache/ProjectExport.json").read_text(encoding="utf-8"))
    blueprints = record.get("snapshot", {}).get("blueprints", {}).get("outputs")
    materials = record.get("snapshot", {}).get("materials", {}).get("outputs", {})
    if not record.get("complete") or blueprints is None or "missing" in blueprints.values():
        raise ValueError("Empty project Blueprint export is incomplete")
    if not materials.get("Data/DefaultMaterial.json") or "missing" in materials.values():
        raise ValueError("Empty project material export is incomplete")


def pack_command(target: str, output: Path) -> tuple[list[str], list[str] | None, str]:
    pack = str(tool(ROOT, "ludork-pack"))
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
    prepare_parser = commands.add_parser("prepare")
    prepare_parser.add_argument("templates", type=Path)
    prepare_parser.add_argument("editor", type=Path)
    pack_parser = commands.add_parser("pack")
    pack_parser.add_argument("target", choices=TARGETS)
    args = parser.parse_args()
    if args.command == "restore":
        restore(args.artifacts.resolve(), args.prefix, args.host, args.templates.resolve())
    elif args.command == "prepare":
        prepare(args.templates.resolve(), args.editor.resolve())
    else:
        package(args.target)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, subprocess.CalledProcessError, OSError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
