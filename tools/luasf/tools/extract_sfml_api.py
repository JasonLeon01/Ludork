from __future__ import annotations

import json
import os
import platform
import re
import subprocess
from pathlib import Path
from typing import Any

from clang import cindex

from .output_files import write_text_if_changed


DEFAULT_MODULES = ("Audio", "Graphics", "Network", "System", "Window")
IGNORED_MACROS = (
    "SFML_AUDIO_API",
    "SFML_GRAPHICS_API",
    "SFML_NETWORK_API",
    "SFML_SYSTEM_API",
    "SFML_WINDOW_API",
)
EXTRA_DEFINES = (
    "_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH",
)
EXCLUDED_HEADERS = {
    "Audio": {
        "AudioResource.hpp",
        "Export.hpp",
        "SoundFileFactory.hpp",
    },
    "Graphics": {
        "Drawable.hpp",
        "Export.hpp",
        "RHI.hpp",
    },
    "Network": {
        "Export.hpp",
        "SocketHandle.hpp",
    },
    "System": {
        "Err.hpp",
        "Exception.hpp",
        "Export.hpp",
        "NativeActivity.hpp",
        "String.hpp",
        "SuspendAwareClock.hpp",
        "Utf.hpp",
    },
    "Window": {
        "CocoaInput.hpp",
        "Event.hpp",
        "Export.hpp",
        "GlResource.hpp",
        "HarmonyKeyboard.hpp",
        "Vulkan.hpp",
    },
}
EXCLUDED_DIRECTORIES = {"Graphics": {"RHI"}}

# Some public aliases are declared in a regular header while the template
# definitions they expose live in an included implementation file.  Associate
# those declarations with the public header so downstream generators still
# produce a single binding unit for the public surface.
DECLARATION_COMPANIONS = {
    "SFML/Graphics/Glsl.hpp": ("SFML/Graphics/Glsl.inl",),
}

DECL_KINDS = {
    cindex.CursorKind.NAMESPACE,
    cindex.CursorKind.CLASS_DECL,
    cindex.CursorKind.STRUCT_DECL,
    cindex.CursorKind.CLASS_TEMPLATE,
    cindex.CursorKind.FUNCTION_TEMPLATE,
    cindex.CursorKind.CXX_METHOD,
    cindex.CursorKind.CONSTRUCTOR,
    cindex.CursorKind.DESTRUCTOR,
    cindex.CursorKind.CONVERSION_FUNCTION,
    cindex.CursorKind.FUNCTION_DECL,
    cindex.CursorKind.FIELD_DECL,
    cindex.CursorKind.ENUM_DECL,
    cindex.CursorKind.ENUM_CONSTANT_DECL,
    cindex.CursorKind.VAR_DECL,
    cindex.CursorKind.TYPEDEF_DECL,
    cindex.CursorKind.TYPE_ALIAS_DECL,
}

FUNCTION_KINDS = {
    cindex.CursorKind.CXX_METHOD,
    cindex.CursorKind.CONSTRUCTOR,
    cindex.CursorKind.DESTRUCTOR,
    cindex.CursorKind.CONVERSION_FUNCTION,
    cindex.CursorKind.FUNCTION_DECL,
    cindex.CursorKind.FUNCTION_TEMPLATE,
}

RECORD_KINDS = {
    cindex.CursorKind.CLASS_DECL,
    cindex.CursorKind.STRUCT_DECL,
    cindex.CursorKind.CLASS_TEMPLATE,
}


def libclang_file() -> Path:
    override = os.environ.get("LIBCLANG_PATH")
    if override:
        candidates = [Path(override)]
    elif platform.system() == "Darwin":
        candidates = [Path(prefix) / "opt/llvm@18/lib/libclang.dylib"
                      for prefix in ("/opt/homebrew", "/usr/local")]
        if not any(path.is_file() for path in candidates):
            try:
                prefix = subprocess.check_output(["brew", "--prefix", "llvm@18"], text=True).strip()
                candidates.append(Path(prefix) / "lib/libclang.dylib")
            except (FileNotFoundError, subprocess.CalledProcessError):
                pass
    elif platform.system() == "Windows":
        candidates = [Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "LLVM/bin/libclang.dll"]
    else:
        candidates = [Path("/usr/lib/llvm-18/lib/libclang.so"), Path("/usr/lib/llvm-18/lib/libclang-18.so.1")]

    for path in candidates:
        if path.is_absolute() and path.is_file():
            return path.resolve()
    raise FileNotFoundError("LLVM 18 libclang not found; set LIBCLANG_PATH to its absolute library file path "
                            f"(checked {', '.join(map(str, candidates))}).")


def clang_system_args(library: Path) -> list[str]:
    prefix = library.parent.parent
    if platform.system() == "Windows":
        clang = library.parent / "clang.exe"
    else:
        clang = prefix / "bin/clang"
    args: list[str] = []
    if clang.is_file():
        resource_dir = subprocess.check_output([str(clang), "-print-resource-dir"], text=True).strip()
        args.extend(["-resource-dir", resource_dir])
    if platform.system() == "Darwin":
        sdk = subprocess.check_output(["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip()
        args.extend(["-isysroot", sdk])
        # Recent SDKs ship libc++ headers that require a newer compiler. Parse
        # with the matching Homebrew headers, retaining the SDK for C/frameworks.
        libcxx = prefix / "include/c++/v1"
        if libcxx.is_dir():
            args.extend(["-nostdinc++", "-isystem", str(libcxx)])
    return args


def access_name(cursor: cindex.Cursor) -> str | None:
    try:
        access = cursor.access_specifier
    except Exception:
        return None

    if access == cindex.AccessSpecifier.PUBLIC:
        return "public"
    if access == cindex.AccessSpecifier.PROTECTED:
        return "protected"
    if access == cindex.AccessSpecifier.PRIVATE:
        return "private"

    parent = cursor.semantic_parent
    if parent and parent.kind == cindex.CursorKind.STRUCT_DECL:
        return "public"
    if parent and parent.kind in RECORD_KINDS:
        return "private"
    return None


def qualified_name(cursor: cindex.Cursor) -> str:
    names: list[str] = []
    current = cursor
    while current and current.kind != cindex.CursorKind.TRANSLATION_UNIT:
        if current.kind == cindex.CursorKind.ENUM_DECL and current.is_anonymous():
            names.append("(unnamed enum)")
        elif current.spelling:
            names.append(current.spelling)
        current = current.semantic_parent
    return "::".join(reversed(names))


def clean_doc(raw_comment: str | None) -> str | None:
    if not raw_comment:
        return None
    cleaned_lines: list[str] = []
    for line in raw_comment.splitlines():
        line = line.strip()
        line = re.sub(r"^/\*+<?\s?", "", line)
        line = re.sub(r"\*/$", "", line)
        line = re.sub(r"^\*+\s?", "", line)
        line = re.sub(r"^//[/!<]*\s?", "", line)
        cleaned_lines.append(line.strip())
    text = "\n".join(cleaned_lines).strip()
    return text or None


def type_info(type_obj: cindex.Type | None) -> dict[str, str] | None:
    if not type_obj or type_obj.kind == cindex.TypeKind.INVALID:
        return None
    canonical = type_obj.get_canonical()
    return {
        "spelling": type_obj.spelling,
        "canonical": canonical.spelling if canonical else type_obj.spelling,
        "kind": str(type_obj.kind).replace("TypeKind.", ""),
    }


def default_value(param: cindex.Cursor) -> str | None:
    tokens = [token.spelling for token in param.get_tokens()]
    if "=" not in tokens:
        return None
    index = tokens.index("=")
    value = " ".join(tokens[index + 1 :]).strip()
    value = re.sub(r"\s*::\s*", "::", value)
    value = re.sub(r"\s*([(),<>])\s*", r"\1", value)
    return value or None


def parameters(cursor: cindex.Cursor) -> list[dict[str, Any]]:
    result: list[dict[str, Any]] = []
    arguments = list(cursor.get_arguments() or [])
    if not arguments and cursor.kind == cindex.CursorKind.FUNCTION_TEMPLATE:
        arguments = [
            child
            for child in cursor.get_children()
            if child.kind == cindex.CursorKind.PARM_DECL
        ]
    for index, arg in enumerate(arguments):
        result.append(
            {
                "name": arg.spelling or f"arg{index}",
                "type": type_info(arg.type),
                "default": default_value(arg),
                "line": arg.location.line if arg.location and arg.location.file else None,
            }
        )
    return result


def base_classes(cursor: cindex.Cursor) -> list[dict[str, Any]]:
    bases: list[dict[str, Any]] = []
    for child in cursor.get_children():
        if child.kind == cindex.CursorKind.CXX_BASE_SPECIFIER:
            bases.append(
                {
                    "name": child.type.spelling,
                    "access": access_name(child),
                    "line": child.location.line if child.location and child.location.file else None,
                }
            )
    return bases


def cursor_file(cursor: cindex.Cursor) -> Path | None:
    location = cursor.location
    if not location or not location.file:
        return None
    try:
        return Path(location.file.name).resolve()
    except OSError:
        return None


def is_in_target_file(cursor: cindex.Cursor, target_file: Path) -> bool:
    source = cursor_file(cursor)
    if source is None:
        return False
    try:
        return source == target_file.resolve()
    except OSError:
        return False


def is_public_surface(cursor: cindex.Cursor) -> bool:
    access = access_name(cursor)
    if access in {"private", "protected"}:
        return False
    parent = cursor.semantic_parent
    while parent and parent.kind != cindex.CursorKind.TRANSLATION_UNIT:
        parent_access = access_name(parent)
        if parent_access in {"private", "protected"}:
            return False
        parent = parent.semantic_parent
    return True


def node_to_dict(
    cursor: cindex.Cursor,
    target_file: Path,
    include_non_public: bool,
) -> dict[str, Any] | list[dict[str, Any]] | None:
    if not is_in_target_file(cursor, target_file):
        return None

    if cursor.kind not in DECL_KINDS:
        return None

    if not include_non_public and not is_public_surface(cursor):
        return None

    if cursor.kind in RECORD_KINDS and not cursor.is_definition():
        return None

    if cursor.kind == cindex.CursorKind.ENUM_DECL and cursor.is_anonymous():
        constants: list[dict[str, Any]] = []
        for child in cursor.get_children():
            if child.kind != cindex.CursorKind.ENUM_CONSTANT_DECL:
                continue
            if not include_non_public and not is_public_surface(child):
                continue
            constant: dict[str, Any] = {
                "kind": "VAR_DECL",
                "name": child.spelling,
                "displayname": child.displayname,
                "qualified_name": qualified_name(child),
                "type": type_info(cursor.enum_type),
                "value": child.enum_value,
                "access": access_name(child),
                "readonly": True,
                "line": child.location.line if child.location and child.location.file else None,
            }
            doc = clean_doc(getattr(child, "raw_comment", None))
            if doc:
                constant["doc"] = doc
            constants.append(constant)
        return constants or None

    item: dict[str, Any] = {
        "kind": str(cursor.kind).replace("CursorKind.", ""),
        "name": cursor.spelling,
        "displayname": cursor.displayname,
        "qualified_name": qualified_name(cursor),
        "access": access_name(cursor),
        "line": cursor.location.line if cursor.location and cursor.location.file else None,
    }

    doc = clean_doc(getattr(cursor, "raw_comment", None))
    if doc:
        item["doc"] = doc

    if cursor.kind in RECORD_KINDS:
        item["base_classes"] = base_classes(cursor)
        if hasattr(cursor, "is_abstract_record"):
            item["abstract"] = cursor.is_abstract_record()

    if cursor.kind in {cindex.CursorKind.CLASS_TEMPLATE, cindex.CursorKind.FUNCTION_TEMPLATE}:
        template_parameters: list[dict[str, Any]] = []
        for child in cursor.get_children():
            if child.kind == cindex.CursorKind.TEMPLATE_TYPE_PARAMETER:
                template_parameters.append({"name": child.spelling, "kind": "type"})
            elif child.kind == cindex.CursorKind.TEMPLATE_NON_TYPE_PARAMETER:
                template_parameters.append(
                    {
                        "name": child.spelling,
                        "kind": "non_type",
                        "type": type_info(child.type),
                    }
                )
        if template_parameters:
            item["template_parameters"] = template_parameters

    if cursor.kind == cindex.CursorKind.FIELD_DECL:
        item["type"] = type_info(cursor.type)
        try:
            item["readonly"] = cursor.type.is_const_qualified()
        except Exception:
            pass

    if cursor.kind in FUNCTION_KINDS:
        item["parameters"] = parameters(cursor)
        if cursor.kind != cindex.CursorKind.CONSTRUCTOR:
            item["return_type"] = type_info(cursor.result_type)
        if hasattr(cursor, "is_static_method"):
            item["static"] = cursor.is_static_method()
        if cursor.kind == cindex.CursorKind.CXX_METHOD and hasattr(cursor, "is_const_method"):
            item["const"] = cursor.is_const_method()
        if cursor.kind == cindex.CursorKind.CONSTRUCTOR:
            if hasattr(cursor, "is_copy_constructor"):
                item["copy_constructor"] = cursor.is_copy_constructor()
            if hasattr(cursor, "is_move_constructor"):
                item["move_constructor"] = cursor.is_move_constructor()
        tokens = [token.spelling for token in cursor.get_tokens()]
        if "delete" in tokens:
            item["deleted"] = True

    if cursor.kind == cindex.CursorKind.ENUM_DECL:
        item["scoped"] = cursor.is_scoped_enum()
        item["type"] = type_info(cursor.enum_type)

    if cursor.kind == cindex.CursorKind.ENUM_CONSTANT_DECL:
        item["value"] = cursor.enum_value

    if cursor.kind == cindex.CursorKind.VAR_DECL:
        item["type"] = type_info(cursor.type)
        tokens = [token.spelling for token in cursor.get_tokens()]
        if "constexpr" in tokens or "const" in tokens:
            item["readonly"] = True

    if cursor.kind in {cindex.CursorKind.TYPEDEF_DECL, cindex.CursorKind.TYPE_ALIAS_DECL}:
        item["type"] = type_info(cursor.underlying_typedef_type)

    children: list[dict[str, Any]] = []
    for child in cursor.get_children():
        parsed = node_to_dict(child, target_file, include_non_public)
        if parsed is not None:
            if isinstance(parsed, list):
                children.extend(parsed)
            else:
                children.append(parsed)
    if children:
        item["children"] = children

    return item


def parse_umbrella(
    index: cindex.Index,
    headers: list[Path],
    include_dir: Path,
    standard: str,
    include_non_public: bool,
    libclang: Path,
) -> tuple[dict[Path, list[dict[str, Any]]], list[str]]:
    args = [
        f"-std={standard}",
        "-x",
        "c++",
        f"-I{include_dir}",
        "-Wno-macro-redefined",
        *[f"-D{macro}=" for macro in IGNORED_MACROS],
        *[f"-D{macro}" for macro in EXTRA_DEFINES],
    ]

    args.extend(clang_system_args(libclang))

    umbrella_name = str(include_dir / "__sfml_api_umbrella.hpp")
    # Module umbrellas also diagnose missing public headers that a glob alone
    # would silently omit. Only selected declarations are exported below.
    includes = [f"SFML/{module}.hpp" for module in DEFAULT_MODULES]
    includes += [header.relative_to(include_dir).as_posix() for header in headers]
    umbrella_content = "\n".join(f"#include <{name}>" for name in includes)
    header_set = {header.resolve() for header in headers}
    declaration_owners: dict[Path, Path] = {header: header for header in header_set}
    for header in headers:
        public_key = header.relative_to(include_dir).as_posix()
        for companion_name in DECLARATION_COMPANIONS.get(public_key, ()):
            companion = (include_dir / companion_name).resolve()
            if not companion.is_file():
                raise FileNotFoundError(
                    f"missing declaration companion for {public_key}: {companion}"
                )
            declaration_owners[companion] = header.resolve()

    tu = index.parse(
        umbrella_name,
        args=args,
        unsaved_files=[(umbrella_name, umbrella_content)],
        options=cindex.TranslationUnit.PARSE_DETAILED_PROCESSING_RECORD
        | cindex.TranslationUnit.PARSE_SKIP_FUNCTION_BODIES,
    )
    errors = [str(diag) for diag in tu.diagnostics if diag.severity >= cindex.Diagnostic.Error]
    if errors:
        raise ValueError("SFML header extraction failed:\n" + "\n".join(errors))
    diagnostics = [diag.spelling for diag in tu.diagnostics]

    declarations_by_file: dict[Path, list[dict[str, Any]]] = {header.resolve(): [] for header in headers}
    for child in tu.cursor.get_children():
        source = cursor_file(child)
        owner = declaration_owners.get(source)
        if owner is None:
            continue
        parsed = node_to_dict(child, source, include_non_public)
        if parsed is not None:
            if isinstance(parsed, list):
                declarations_by_file[owner].extend(parsed)
            else:
                declarations_by_file[owner].append(parsed)
    return declarations_by_file, diagnostics


def collect_headers(include_dir: Path) -> list[Path]:
    # GraphicsBackend.hpp distinguishes the MRB public surface from plain SFML.
    required = ["SFML/Config.hpp", "SFML/Graphics/GraphicsBackend.hpp",
                *(f"SFML/{module}.hpp" for module in DEFAULT_MODULES)]
    for name in required:
        if not (include_dir / name).is_file():
            raise FileNotFoundError(f"Missing SFML-ME header: {include_dir / name}")
    headers: list[Path] = []
    for module in DEFAULT_MODULES:
        module_dir = include_dir / "SFML" / module
        excluded = EXCLUDED_HEADERS[module]
        module_headers = [header for header in module_dir.rglob("*.hpp")
                          if header.name not in excluded and not any(
                              part in EXCLUDED_DIRECTORIES.get(module, ())
                              for part in header.relative_to(module_dir).parts[:-1])]
        if not module_headers:
            raise FileNotFoundError(f"No SFML-ME public headers in {module_dir}")
        headers.extend(module_headers)
    return sorted(headers, key=lambda path: path.as_posix())


def extract_api(include_dir: Path, output: Path) -> dict[str, Any]:
    headers = collect_headers(include_dir)
    libclang = libclang_file()
    cindex.Config.set_library_file(str(libclang))
    declarations, diagnostics = parse_umbrella(
        cindex.Index.create(), headers, include_dir, "c++20", False, libclang,
    )
    files = [{
        "path": header.relative_to(include_dir).as_posix(),
        "module": header.relative_to(include_dir / "SFML").parts[0],
        "declarations": declarations[header.resolve()],
    } for header in headers]
    api = {
        "schema_version": 1,
        "generator": Path(__file__).name,
        "platform": platform.system(),
        "libclang": libclang.name,
        "include_dir": ".",
        "standard": "c++20",
        "modules": list(DEFAULT_MODULES),
        "excluded_headers": {module: sorted(names) for module, names in EXCLUDED_HEADERS.items()},
        "header_count": len(headers),
        "files": files,
        "diagnostics": {"__sfml_api_umbrella.hpp": diagnostics} if diagnostics else {},
    }
    write_text_if_changed(output, json.dumps(api, ensure_ascii=False, indent=2))
    print(f"Extracted {len(files)} SFML-ME headers to {output}")
    return api
