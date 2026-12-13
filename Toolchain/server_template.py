from __future__ import annotations

import argparse
import os
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path, PurePosixPath
import shutil
import sys

from .file_replace import remove_tree
from .file_workers import process_worker_count


# The source checkout can also host a running server. Only publish template inputs.
FILES = frozenset({
    ".emmyrc.json", ".gitattributes", ".gitignore", "README.md", "deploy.bat", "deploy.sh",
    "eslint.config.mjs", "package-lock.json", "package.json", "tsconfig.build.json", "tsconfig.json",
    "backend/access-limits.ts", "backend/application.ts", "backend/authentication.ts", "backend/binary.ts",
    "backend/channels.ts", "backend/client-address.ts", "backend/config.ts", "backend/coroutine-locks.ts",
    "backend/crypto-service.ts", "backend/errors.ts", "backend/host-values.ts", "backend/identity.ts",
    "backend/instance-lock.ts", "backend/json.ts", "backend/lua-bridge.ts", "backend/lua-files.ts", "backend/lua-project.ts",
    "backend/lua-runtime.ts", "backend/lua-scheduler.ts", "backend/lua-services.ts", "backend/lua-timers.ts",
    "backend/lua-worker.ts", "backend/main.ts", "backend/management.ts", "backend/net-protocol.ts",
    "backend/net-server.ts", "backend/storage.ts", "backend/storage-io.ts", "backend/storage-index.ts",
    "backend/storage-inspector.ts", "backend/storage-journal.ts", "backend/storage-project.ts",
    "backend/storage-worker.ts", "backend/wire.ts",
    "frontend/index.html", "frontend/vite.config.ts", "frontend/src/App.tsx", "frontend/src/DataBrowser.tsx",
    "frontend/src/Icons.tsx", "frontend/src/Login.tsx", "frontend/src/LuaDataTree.tsx", "frontend/src/QueryPanel.tsx",
    "frontend/src/PageControls.tsx",
    "frontend/src/StatusStrip.tsx", "frontend/src/api.ts", "frontend/src/luaFormat.ts", "frontend/src/main.tsx",
    "frontend/src/style.css", "frontend/src/theme.ts",
    "lua/Framework/AOI.lua", "lua/Framework/Room.lua", "lua/Framework/Net.lua", "lua/Main.lua",
    "lua/stub/Framework/AOI.d.lua", "lua/stub/Framework/Room.d.lua",
    "lua/stub/Context.d.lua", "lua/stub/Framework/Net.d.lua",
    "lua/stub/Host.d.lua",
    "third-party/README.md", "third-party/lua-LICENSE.txt", "third-party/react-LICENSE.txt",
    "third-party/react-dom-LICENSE.txt", "third-party/scheduler-LICENSE.txt", "third-party/wasmoon-LICENSE.txt",
    "third-party/ws-LICENSE.txt",
    "tools/build.mjs", "tools/common.mjs", "tools/deploy.mjs", "tools/project.mjs", "tools/start.mjs",
})
DIRECTORIES = frozenset(parent.as_posix() for name in FILES for parent in PurePosixPath(name).parents)


def link_common(server: Path, scripts: Path, *, final_project: Path | None = None) -> None:
    lua = server / "lua"
    common = scripts / "Common"
    for path in (server, lua, scripts, common):
        if path.is_symlink() or path.is_junction() or not path.is_dir():
            raise ValueError(f"Expected a real directory: {path}")
    entry = lua / "Common"
    if entry.is_symlink() or entry.is_junction():
        if entry.resolve(strict=True) == common.resolve(strict=True):
            return
        raise ValueError(f"Unexpected Common link: {entry}")
    if os.path.lexists(entry):
        raise ValueError(f"Cannot replace existing Common directory: {entry}")
    if os.name == "nt":
        import _winapi
        target = final_project / "Scripts/Common" if final_project else common
        _winapi.CreateJunction(str(target.absolute()), str(entry.absolute()))
    else:
        entry.symlink_to(os.path.relpath(common, lua), target_is_directory=True)


def common_files(source: Path, *, exact: bool = False) -> dict[str, Path]:
    common = source / "lua/Common"
    if not exact and source.name == "Server":
        project = source.parent.resolve()
        scripts = project / ("Scripts" if (project / "Main.proj").is_file() else "Game/Scripts")
        expected = scripts / "Common"
        if expected.is_dir():
            if expected.resolve() != expected or (os.path.lexists(common) and common.resolve(strict=True) != expected):
                raise ValueError(f"Unexpected Common path: {common}")
            common = expected
    if not exact and not os.path.lexists(common):
        return {}
    if common.is_symlink() or common.is_junction() or not common.is_dir():
        raise ValueError(f"Invalid Common directory: {common}")
    files = {}
    for path in common.rglob("*"):
        if path.is_symlink() or path.is_junction():
            raise ValueError(f"Unexpected link in Common: {path}")
        if path.is_file() and path.suffix == ".lua" and not path.name.endswith(".d.lua"):
            files["lua/Common/" + path.relative_to(common).as_posix()] = path
        elif exact and not path.is_dir():
            raise ValueError(f"Unexpected Common file: {path}")
    return files


def validate_source(source: Path, *, exact: bool = False) -> None:
    for name in DIRECTORIES:
        path = source / name
        if path.is_symlink() or path.is_junction() or not path.is_dir():
            raise ValueError(f"Invalid Server template directory: {path}")
        if exact:
            for child in path.iterdir():
                relative = child.relative_to(source).as_posix()
                if relative != "lua/Common" and relative not in DIRECTORIES and relative not in FILES:
                    raise ValueError(f"Unexpected Server template entry: {child}")
    if exact:
        common_files(source, exact=True)
    for name in FILES:
        path = source / name
        if path.is_symlink() or not path.is_file() or path.stat().st_size == 0:
            raise ValueError(f"Invalid Server template file: {path}")


def copy_template(source: Path, destination: Path, *, project: Path | None = None) -> None:
    validate_source(source)
    if destination.resolve().is_relative_to(source.resolve()):
        raise ValueError("The project Server directory must be outside the source template.")
    destination.mkdir(parents=True)
    try:
        for name in DIRECTORIES:
            (destination / name).mkdir(parents=True, exist_ok=True)

        inputs = {name: source / name for name in FILES}
        if project is None:
            (destination / "lua/Common").mkdir()
            inputs.update(common_files(source))
        else:
            link_common(destination, destination.parent / "Scripts", final_project=project)

        def copy(name: str) -> None:
            target = destination / name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(inputs[name], target)

        with ThreadPoolExecutor(max_workers=min(len(inputs), process_worker_count())) as workers:
            list(workers.map(copy, inputs))
    except BaseException:
        remove_tree(destination)
        raise


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="ludork-pack server-template")
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--project", type=Path, help="Link the new project's Scripts/Common at its final path")
    parsed = parser.parse_args(arguments)
    try:
        copy_template(parsed.source, parsed.destination, project=parsed.project)
        return 0
    except (OSError, ValueError) as error:
        print(f"Server template creation failed: {error}", file=sys.stderr)
        return 1
