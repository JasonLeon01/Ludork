from __future__ import annotations

import pathlib
import tempfile

from .package_process import run
from .tool_paths import resolve_toolchain_directory, tool_command


def prepare_generated_sources(project: pathlib.Path, destination: pathlib.Path) -> None:
    toolchain = resolve_toolchain_directory()
    codegen = tool_command(toolchain, "codegen")
    generated = destination / "Generated"
    engine = project / "Engine"
    source = engine / "Source"
    runtime = engine / "Runtime/include"
    modules = {
        "Engine": (source / "Core/include", runtime / "Runtime"),
        "GlobalCore": (source / "Global/include",),
        "GlobalFunctions": (source / "GlobalFunctions/include",),
    }
    run([*tool_command(toolchain, "check"), "impl-boundary-check", project])
    run([*codegen, "runtime-constants", "cpp", project, generated])
    registries: list[str] = []
    with tempfile.TemporaryDirectory(prefix="ludork-apple-bindgen-") as temporary:
        scratch = pathlib.Path(temporary)
        for module, headers in modules.items():
            arguments: list[str | pathlib.Path] = [
                *codegen, "core-bindgen", "--source-root", source, "--module", module,
                "--bindings-directory", generated / module,
                "--bindings-manifest", scratch / f"{module}.manifest",
                "--bindings-stamp", scratch / f"{module}.stamp",
                "--metadata-stamp", scratch / f"{module}.metadata.stamp",
                "--stub", scratch / f"{module}.d.lua",
                "--scripts-directory", scratch,
                "--require-enum-modules", project / "Scripts",
                "--callback-codecs", engine / "ThirdParty/LuaSF/callback_codecs.json",
                "--include-directory", headers[0], "--include-directory", runtime,
                *registries,
            ]
            for directory in headers:
                arguments.extend(("--header-directory", directory))
            run(arguments)
            for directory in headers:
                registries.extend(("--type-registry", f"{module}={directory}"))
