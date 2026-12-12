from __future__ import annotations

import argparse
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
    "backend/instance-lock.ts", "backend/json.ts", "backend/lua-bridge.ts", "backend/lua-project.ts",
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
    "lua/Framework/AOI.lua", "lua/Framework/Room.lua", "lua/Framework/Net.lua", "lua/templates/Main.lua",
    "lua/stub/Framework/AOI.d.lua", "lua/stub/Framework/Room.d.lua",
    "lua/stub/Context.d.lua", "lua/stub/Framework/Net.d.lua",
    "lua/stub/Host.d.lua",
    "third-party/README.md", "third-party/lua-LICENSE.txt", "third-party/react-LICENSE.txt",
    "third-party/react-dom-LICENSE.txt", "third-party/scheduler-LICENSE.txt", "third-party/wasmoon-LICENSE.txt",
    "third-party/ws-LICENSE.txt",
    "tools/build.mjs", "tools/deploy.mjs", "tools/project.mjs", "tools/start.mjs",
})
DIRECTORIES = frozenset(parent.as_posix() for name in FILES for parent in PurePosixPath(name).parents)


def validate_source(source: Path, *, exact: bool = False) -> None:
    for name in DIRECTORIES:
        path = source / name
        if path.is_symlink() or path.is_junction() or not path.is_dir():
            raise ValueError(f"Invalid Server template directory: {path}")
        if exact:
            for child in path.iterdir():
                relative = child.relative_to(source).as_posix()
                if relative not in DIRECTORIES and relative not in FILES:
                    raise ValueError(f"Unexpected Server template entry: {child}")
    for name in FILES:
        path = source / name
        if path.is_symlink() or not path.is_file() or path.stat().st_size == 0:
            raise ValueError(f"Invalid Server template file: {path}")


def copy_template(source: Path, destination: Path) -> None:
    validate_source(source)
    if destination.resolve().is_relative_to(source.resolve()):
        raise ValueError("The project Server directory must be outside the source template.")
    destination.mkdir(parents=True)
    try:
        for name in DIRECTORIES:
            (destination / name).mkdir(parents=True, exist_ok=True)

        def copy(name: str) -> None:
            shutil.copy(source / name, destination / name)

        with ThreadPoolExecutor(max_workers=min(len(FILES), process_worker_count())) as workers:
            list(workers.map(copy, FILES))
    except BaseException:
        remove_tree(destination)
        raise


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="ludork-pack server-template")
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    parsed = parser.parse_args(arguments)
    try:
        copy_template(parsed.source, parsed.destination)
        return 0
    except (OSError, ValueError) as error:
        print(f"Server template creation failed: {error}", file=sys.stderr)
        return 1
