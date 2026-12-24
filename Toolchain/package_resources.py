from __future__ import annotations

import pathlib
import shutil
import sys

from .finalize_package import finalize_staged_package, resolve_finalization_inputs
from .ldpak import validate_ldpak_source
from .pack_error import DataCodecError, PackError
from .package_contents import copy_package_inputs
from .package_staging import package_staging
from .packaging_metadata import PackageMetadata
from .packaging_constants import EXIT_PROJECT, RUNTIME_LEGAL_FILES
from .template_contents import copy_runtime_legal_files


def copy_package_legal_files(project: pathlib.Path, destination: pathlib.Path, ffmpeg: bool,
                             repository: pathlib.Path | None = None) -> None:
    licenses = project / "Licenses"
    if repository is not None and project == repository / "Game":
        copy_runtime_legal_files(repository, project, destination, platform=sys.platform, include_ffmpeg=ffmpeg)
    elif licenses.is_dir():
        shutil.copytree(licenses, destination / "Licenses")
    for name in RUNTIME_LEGAL_FILES:
        source = project / name
        if source.is_file():
            shutil.copy2(source, destination / name)
    if ffmpeg and (project / "ThirdPartySource").is_dir():
        shutil.copytree(project / "ThirdPartySource", destination / "ThirdPartySource")
        build_scripts = project / "Engine/cmake/FFmpeg"
        shutil.copytree(build_scripts, destination / "ThirdPartySource/FFmpeg-Build", dirs_exist_ok=True)


def prepare_runtime_resources(
    project: pathlib.Path,
    destination: pathlib.Path,
    *,
    metadata: PackageMetadata,
    registry: pathlib.Path,
    licenses: bool,
    compile_lua: bool,
    encrypt_shaders: bool,
    encrypt_data: bool,
    use_ldpak: bool,
    third_party: bool = False,
    excluded_paths: frozenset[str] = frozenset(),
) -> None:
    if registry is None:
        raise TypeError("A prepared UI registry path is required for package resources.")
    if use_ldpak:
        validate_ldpak_source(project)
    try:
        with package_staging(destination) as working_root:
            copy_package_inputs(project, working_root, licenses=licenses, third_party=third_party,
                                excluded_paths=excluded_paths)
            metadata.write_build_info(working_root)
            inputs = resolve_finalization_inputs(working_root, registry=registry)
            finalize_staged_package(
                working_root,
                inputs,
                encrypt_shaders_enabled=encrypt_shaders,
                encrypt_data_enabled=encrypt_data,
                compile_lua_enabled=compile_lua,
                use_ldpak=use_ldpak,
            )
    except DataCodecError as exception:
        raise PackError(str(exception), EXIT_PROJECT) from exception
