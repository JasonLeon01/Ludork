from __future__ import annotations

import argparse
from dataclasses import replace
from pathlib import Path
import sys
import tempfile

from . import macos_sign
from .apple_build import build_application
from .apple_project import add_resource_arguments, resolve_project
from .apple_signing import require_macos
from .ios_toolchain import require_cmake, require_xcode_tools, resolve_cmake, resolve_developer_dir
from .ldpak import validate_runtime_ldpak_layout
from .pack_error import PackError
from .package_staging import package_staging
from .packaging_constants import EXIT_PROJECT
from .packaging_metadata import load_package_metadata, read_package_metadata
from .packaging_names import validate_output_directory


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="ludork-toolchain pack macos-pack")
    parser.add_argument("project", type=Path)
    parser.add_argument("dist", type=Path, nargs="?")
    parser.add_argument("--metadata", type=Path)
    add_resource_arguments(parser)
    macos_sign.add_signing_arguments(parser)
    parser.set_defaults(runtime_bundle=[], preview_template=[], templates=False, standalone=False,
                        enable_virtual_joystick=False, enable_performance_monitor=False)
    args = parser.parse_args(arguments)
    try:
        require_macos("macOS packaging")
        project = resolve_project(args.project, args)
        metadata = load_package_metadata(args.metadata) if args.metadata else read_package_metadata(project)
        output = validate_output_directory(project, (args.dist or project / "dist") / f"{metadata.package_name}.app")
        developer_dir = resolve_developer_dir("MacOSX")
        require_xcode_tools(developer_dir, "macosx")
        cmake = resolve_cmake()
        require_cmake(cmake)
        signing = macos_sign.read_signing_inputs(args, output)
        if args.check:
            macos_sign.execute(signing)
            print("Packaging prerequisites and signing material are ready.")
            return 0

        with package_staging(output) as staged:
            with tempfile.TemporaryDirectory(prefix="ludork-macos-", dir=staged.parent) as temporary:
                application = build_application(
                    project, Path(temporary), "macos", metadata, args,
                    developer_dir=developer_dir, cmake=cmake, destination="generic/platform=macOS",
                    settings=["CODE_SIGNING_ALLOWED=NO"],
                )
                validate_runtime_ldpak_layout(application / "Contents/Resources", args.use_ldpak)
                macos_sign.execute(replace(signing, target=application))
                application.rename(staged)
        print(f"Pack complete: {output}")
        return 0
    except PackError as error:
        print(f"Error: {error}", file=sys.stderr)
        return error.exit_code
    except (OSError, RuntimeError, ValueError) as error:
        print(f"Error: {error}", file=sys.stderr)
        return EXIT_PROJECT
    except KeyboardInterrupt:
        print("macOS packaging cancelled.", file=sys.stderr)
        return 130


if __name__ == "__main__":
    raise SystemExit(main())
