from __future__ import annotations

import os
import pathlib
import shutil

from .pack_error import PackError
from .packaging_constants import EXIT_TOOLCHAIN
from .windows_toolchain import find_msvc, msvc_environment, project_compiler


def windows_bash_and_make(tools: pathlib.Path, paths: str) -> tuple[pathlib.Path, pathlib.Path]:
    git = shutil.which("git.exe", path=paths)
    bash_candidates = [pathlib.Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "Git/bin/bash.exe"]
    if git:
        bash_candidates.append(pathlib.Path(git).parent.parent / "bin/bash.exe")
    found_bash = shutil.which("bash.exe", path=paths)
    if found_bash:
        bash_candidates.append(pathlib.Path(found_bash))
    bash = next((path for path in bash_candidates if path.is_file()
                 and ((path.parent.parent / "usr/bin/cygpath.exe").is_file()
                      or (path.parent / "cygpath.exe").is_file())), None)
    make_candidates = [tools / "gnu-make/gnumake.exe", tools.parent / ".tools/gnu-make/gnumake.exe"]
    found_make = shutil.which("gnumake.exe", path=paths) or shutil.which("make.exe", path=paths)
    if found_make:
        make_candidates.append(pathlib.Path(found_make))
    make = next((path for path in make_candidates if path.is_file()), None)
    if bash is None or make is None:
        raise PackError("Windows FFmpeg packaging requires Git Bash and GNU Make.", EXIT_TOOLCHAIN)
    return bash, make


def windows_ffmpeg_tools(
    tools: pathlib.Path, project: pathlib.Path, ndk_clang: pathlib.Path,
) -> tuple[pathlib.Path, pathlib.Path, pathlib.Path, dict[str, str]]:
    environment = os.environ.copy()
    bash, make = windows_bash_and_make(tools, environment.get("PATH", ""))
    selected = pathlib.Path(project_compiler(project))
    if selected.name.lower() == "g++.exe":
        host_cc = selected.with_name("gcc.exe")
        if not host_cc.is_file():
            raise PackError(f"MinGW host C compiler was not found: {host_cc}", EXIT_TOOLCHAIN)
    else:
        try:
            environment = msvc_environment(find_msvc())
        except ValueError as error:
            raise PackError(str(error), EXIT_TOOLCHAIN) from error
        host_cc = ndk_clang
    return bash, make, host_cc, environment
