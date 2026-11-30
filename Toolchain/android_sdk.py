"""Select compatible, installed packages from an Android SDK."""

from __future__ import annotations

import os
import re
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

from .pack_error import PackError
from .packaging_constants import EXIT_TOOLCHAIN


MINIMUM_COMPILE_SDK = 33
MAXIMUM_COMPILE_SDK = (37, 0)
MINIMUM_BUILD_TOOLS = (36, 0, 0)


def host_binary(name: str) -> str:
    return name + ".exe" if os.name == "nt" else name


def package_properties(root: Path) -> dict[str, str]:
    properties = root / "source.properties"
    if not properties.is_file():
        raise ValueError("source.properties is missing")
    values = {}
    for line in properties.read_text(encoding="utf-8").splitlines():
        key, separator, value = line.partition("=")
        if separator and not key.lstrip().startswith("#"):
            values[key.strip()] = value.strip()
    return values


def lowest_package[T](directory: Path, requirement: str,
                      inspect: Callable[[Path], T], version: Callable[[T], tuple[int, ...]]) -> T:
    candidates = []
    reasons = []
    if directory.is_dir():
        for path in sorted(directory.iterdir()):
            if path.is_dir() and not path.name.startswith("."):
                try:
                    candidates.append(inspect(path))
                except (ValueError, OSError) as error:
                    reasons.append(f"Skipping {path}: {error}")
    if not candidates:
        raise PackError(f"{requirement} was not found under {directory}."
                        + "".join(f"\n{reason}" for reason in reasons), EXIT_TOOLCHAIN)
    for reason in reasons:
        print(reason)
    return min(candidates, key=version)


@dataclass(frozen=True)
class AndroidPlatform:
    path: Path
    major: int
    minor: int
    extension: int

    @property
    def gradle_release(self) -> str:
        settings = []
        if self.minor:
            settings.append(f"minorApiLevel = {self.minor}")
        if self.extension:
            settings.append(f"sdkExtension = {self.extension}")
        config = " { " + "; ".join(settings) + " }" if settings else ""
        return f"release({self.major})" + config


def inspect_platform(path: Path) -> AndroidPlatform:
    properties = package_properties(path)
    if (properties.get("AndroidVersion.CodeName", "") not in ("", "REL")
            or properties.get("AndroidVersion.PreviewSdkInt", "0") != "0"
            or properties.get("AndroidVersion.BetaVersion")):
        raise ValueError("preview platform")
    match = re.fullmatch(r"android-(\d+)(?:\.(\d+))?(?:-ext(\d+))?", path.name)
    if not match:
        raise ValueError("unrecognised stable platform directory")
    major, minor, extension = (int(value or 0) for value in match.groups())
    api = properties.get("AndroidVersion.ApiLevel", "").split(".")
    if int(api[0]) != major or (len(api) > 1 and int(api[1]) != minor):
        raise ValueError("API level does not match source.properties")
    if extension and int(properties.get("AndroidVersion.ExtensionLevel", "0")) != extension:
        raise ValueError("extension level does not match source.properties")
    if major < MINIMUM_COMPILE_SDK or (major, minor) > MAXIMUM_COMPILE_SDK:
        raise ValueError(f"supported compile SDK range is {MINIMUM_COMPILE_SDK}–{MAXIMUM_COMPILE_SDK[0]}")
    for name in ("android.jar", "core-for-system-modules.jar", "build.prop"):
        if not (path / name).is_file():
            raise ValueError(f"{name} is missing")
    return AndroidPlatform(path, major, minor, extension)


@dataclass(frozen=True)
class AndroidBuildTools:
    path: Path
    version: tuple[int, ...]
    aapt: Path
    zipalign: Path
    apksigner: Path


def inspect_build_tools(path: Path) -> AndroidBuildTools:
    revision = package_properties(path).get("Pkg.Revision", "")
    if not re.fullmatch(r"\d+\.\d+\.\d+", revision) or path.name != revision:
        raise ValueError(f"not a stable Build Tools revision: {revision}")
    version = tuple(map(int, revision.split(".")))
    if version < MINIMUM_BUILD_TOOLS:
        raise ValueError("Android Gradle plugin requires Build Tools 36.0.0 or newer")
    for name in ("aapt", "aapt2", "aidl", "zipalign", "dexdump", "split-select"):
        binary = path / host_binary(name)
        if not binary.is_file() or not os.access(binary, os.X_OK):
            raise ValueError(f"{binary.name} is missing or not executable")
    for name in ("lib/apksigner.jar", "lib/d8.jar", "core-lambda-stubs.jar"):
        if not (path / name).is_file():
            raise ValueError(f"{name} is missing")
    return AndroidBuildTools(path, version, path / host_binary("aapt"), path / host_binary("zipalign"),
                             path / "lib/apksigner.jar")


@dataclass(frozen=True)
class AndroidSdk:
    root: Path
    platform: AndroidPlatform
    build_tools: AndroidBuildTools


def android_sdk_at(root: Path) -> AndroidSdk:
    platform = lowest_package(root / "platforms", f"A complete stable Android SDK Platform {MINIMUM_COMPILE_SDK}+",
                              inspect_platform, lambda p: (p.major, p.minor, p.extension))
    build_tools = lowest_package(root / "build-tools", "Complete stable Android Build Tools 36.0.0+",
                                 inspect_build_tools, lambda tools: tools.version)
    return AndroidSdk(root, platform, build_tools)
