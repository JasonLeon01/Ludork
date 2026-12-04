"""Generate the LuaSF and LuaGlue source projects from Ludork's SFML-ME headers."""

import argparse
from pathlib import Path
import subprocess
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sfml_include", type=Path, help="absolute directory containing SFML/Config.hpp")
    parser.add_argument("staging", type=Path, help="empty staging directory for LuaSF/ and LuaGlue/")
    args = parser.parse_args()
    if not args.sfml_include.is_absolute():
        parser.error("sfml_include must be an absolute path")
    include = args.sfml_include.resolve()
    source = Path(__file__).resolve().parent
    staging = args.staging.resolve()
    if staging.is_relative_to(include) or staging.is_relative_to(source):
        parser.error("staging must be outside the generator sources and SFML headers")
    if staging.exists() and (not staging.is_dir() or any(staging.iterdir())):
        parser.error(f"staging is not an empty directory: {staging}")

    try:
        from clang import cindex
    except ModuleNotFoundError as error:
        parser.exit(1, f"{error}; install {source / 'requirements.txt'} in the generator environment\n")
    from tools.extract_sfml_api import extract_api
    from tools.generate_build_files import generate_build_files
    from tools.generate_glue_bindings import generate_bindings

    try:
        output = staging / "LuaSF"
        api = extract_api(include, output / "sfml_api.json")
        generate_bindings(api, output)
        generate_build_files(api, source, include, staging)
    except (OSError, ValueError, cindex.LibclangError, cindex.TranslationUnitLoadError, subprocess.CalledProcessError) as error:
        print(f"LuaSF generation failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
