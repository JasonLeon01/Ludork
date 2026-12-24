from __future__ import annotations

import argparse
import os
from pathlib import Path

from . import server_config
from .apple_project import generate_project
from .fetchcontent_cache import cached_dependency_sources
from .ios_toolchain import run_streaming
from .pack_error import PackError
from .packaging_metadata import PackageMetadata
from .packaging_names import artifact_name


def build_application(project: Path, workspace: Path, platform: str, metadata: PackageMetadata,
                      args: argparse.Namespace, *, developer_dir: Path, cmake: Path,
                      destination: str, settings: list[str]) -> Path:
    root = workspace / "Project"
    products = workspace / "Products"
    local = workspace / "Local"
    generate_project(project, root, platform, metadata, args, direct_build=True)
    server_config.generate(local, "Release", project=project)
    sources = cached_dependency_sources(project, preferred_roots=(project / f"build/{platform}/_deps",))
    (local / "Dependencies.cmake").write_text("".join(
        f'set(FETCHCONTENT_SOURCE_DIR_{name} [==[{source}]==] CACHE PATH "")\n'
        for name, source in sources.items()
    ), encoding="utf-8")
    environment = {key: value for key, value in os.environ.items() if not key.startswith("LUDORK_")}
    environment["DEVELOPER_DIR"] = str(developer_dir)
    run_streaming([
        "xcodebuild", "-project", str(root / "Main.xcodeproj"), "-scheme", "Main",
        "-configuration", "Release", "-sdk", "iphoneos" if platform == "ios" else "macosx",
        "-destination", destination, "-derivedDataPath", str(workspace / "DerivedData"),
        f"CONFIGURATION_BUILD_DIR={products}", f"LUDORK_CMAKE={cmake}", f"LUDORK_DIRECT_BUILD={local}",
        *settings, "build",
    ], environment=environment, cwd=root)
    application = products / f"{artifact_name(metadata.app_name)}.app"
    if not application.is_dir():
        raise PackError(f"Xcode did not produce the expected application: {application}")
    return application
