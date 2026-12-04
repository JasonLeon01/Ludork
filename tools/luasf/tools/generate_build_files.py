from __future__ import annotations

import hashlib
import json
import re
import os
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from .output_files import copy_file_if_changed, write_text_if_changed
from .replace_model import (
    BINDING_PLATFORM_GUARDS,
    MANUAL_DEPENDENCIES,
    MANUAL_HEADER_DECLARATION_PREFIX_OWNERS,
    MANUAL_HEADER_OWNERS,
    MODULE_ORDER,
    TEMPLATE_SPECIALIZATION_OVERRIDES,
    TYPE_DECL_KINDS,
    callback_codec_manifest,
)


SCHEMA_VERSION = 1
ORDER_CACHE_VERSION = 4
INCLUDE_RE = re.compile(r'#\s*include\s+[<"]([^">]+)[">]')

@dataclass(frozen=True)
class BindingEntry:
    name: str
    include_path: str
    source_path: str
    header_path: str
    module: str
    manual: bool
    order_hint: int


def clean_cpp_type(value: str) -> str:
    value = (value or "").strip()
    value = re.sub(r"\s+", " ", value)
    value = value.replace(" &", "&").replace("& ", "&")
    value = value.replace(" *", "*").replace("* ", "*")
    value = value.replace("< ", "<").replace(" >", ">")
    value = value.replace(" ,", ",")
    return value


def rel(path: Path, root: Path) -> str:
    return path.resolve().relative_to(root.resolve()).as_posix()


def write_callback_codec_manifest(path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    write_text_if_changed(path,
        json.dumps(callback_codec_manifest(), ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
    )


def copy_support_sources(source_root: Path, output_root: Path, glue_root: Path) -> None:
    inputs = [*sorted((source_root / "include").glob("*.hpp")),
              *sorted((source_root / "include").glob("*.inl")),
              *sorted((source_root / "src").glob("*.cpp")),
              source_root / "tools/lua_stub_dump.cpp", source_root / "LICENSE"]
    copies = [(path, output_root / path.relative_to(source_root)) for path in inputs]
    glue = source_root / "LuaGlue"
    if not (glue / "CMakeLists.txt").is_file() or not (glue / "LICENSE").is_file():
        raise FileNotFoundError(f"Incomplete LuaGlue sources in {glue}")
    copies.extend((path, glue_root / path.relative_to(glue)) for path in glue.rglob("*") if path.is_file())
    with ThreadPoolExecutor(max_workers=min(len(copies), os.cpu_count() or 1)) as pool:
        list(pool.map(copy_file_if_changed, *zip(*copies)))


def discover_entries(api: dict[str, Any], output_root: Path) -> dict[str, BindingEntry]:
    entries: dict[str, BindingEntry] = {}

    manual_header_root = output_root / "include"
    manual_source_root = output_root / "src"
    for index, header in enumerate(sorted(manual_header_root.glob("bind_*.hpp"))):
        source = manual_source_root / f"{header.stem}.cpp"
        if not source.is_file():
            raise FileNotFoundError(source)
        entries[header.stem] = BindingEntry(
            name=header.stem,
            include_path=header.name,
            source_path=rel(source, output_root),
            header_path=rel(header, output_root),
            module="manual",
            manual=True,
            order_hint=index,
        )

    for index, file_item in enumerate(api.get("files", [])):
        module = file_item["module"]
        stem = Path(file_item["path"]).stem
        name = f"bind_{stem}"
        if name in entries:
            continue
        header = output_root / "include" / module / f"{name}.hpp"
        source = output_root / "src" / module / f"{name}.cpp"
        if not header.is_file() or not source.is_file():
            raise FileNotFoundError(f"Missing generated binding for {file_item['path']}: {header} or {source}")
        entries[name] = BindingEntry(
            name=name,
            include_path=f"{module}/{name}.hpp",
            source_path=rel(source, output_root),
            header_path=rel(header, output_root),
            module=module,
            manual=False,
            order_hint=index,
        )

    return entries


def walk_declarations(items: list[dict[str, Any]]):
    for item in items:
        yield item
        yield from walk_declarations(item.get("children", []))


def owner_for_header_stem(header_stem: str, entries: dict[str, BindingEntry]) -> str | None:
    owner = MANUAL_HEADER_OWNERS.get(header_stem, f"bind_{header_stem}")
    if owner in entries:
        return owner
    return None


def owner_for_header_declaration(header_stem: str, type_name: str, entries: dict[str, BindingEntry]) -> str | None:
    owner = owner_for_header_stem(header_stem, entries)
    if owner:
        return owner

    for prefix, prefix_owner in MANUAL_HEADER_DECLARATION_PREFIX_OWNERS.get(header_stem, {}).items():
        if type_name.startswith(prefix) and prefix_owner in entries:
            return prefix_owner
    return None


def namespace_text(scopes: list[tuple[str, str]]) -> str:
    names = [name for kind, name in scopes if kind in {"namespace", "type"} and name]
    return "::".join(names)


def qualify_name(name: str, scopes: list[tuple[str, str]]) -> str:
    name = name.strip()
    if name.startswith("::"):
        return name[2:]
    if "::" in name:
        return name

    current_namespace = namespace_text(scopes)
    if current_namespace:
        return f"{current_namespace}::{name}"
    return name


def add_type_owner(owners: dict[str, str], type_name: str, owner: str) -> None:
    type_name = clean_cpp_type(type_name)
    owners.setdefault(type_name, owner)
    if type_name.count("::") == 1:
        owners.setdefault(type_name.rsplit("::", 1)[1], owner)


def qualified_type_candidates(type_text: str, scopes: list[tuple[str, str]]) -> list[str]:
    type_text = clean_cpp_type(type_text)
    if not type_text:
        return []
    if type_text.startswith("::"):
        return [type_text[2:]]

    candidates = [type_text]
    if re.match(r"^[A-Za-z_]\w*(?:::|<|$)", type_text):
        scope_names = [name for kind, name in scopes if kind == "namespace" and name]
        for index in range(len(scope_names), 0, -1):
            candidates.append(f"{'::'.join(scope_names[:index])}::{type_text}")

    seen: set[str] = set()
    return [candidate for candidate in candidates if not (candidate in seen or seen.add(candidate))]


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//.*", "", text)


def scan_header_type_owners(
    header_path: Path,
    entries: dict[str, BindingEntry],
    owners: dict[str, str],
    aliases: list[tuple[str, list[str]]],
) -> None:
    text = strip_comments(header_path.read_text(encoding="utf-8", errors="ignore"))
    header_stem = header_path.stem
    scopes: list[tuple[str, str]] = []
    pending_scope: tuple[str, str] | None = None

    for raw_line in text.splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue

        consumed_opens = 0
        if pending_scope and line.startswith("{"):
            scopes.append(pending_scope)
            pending_scope = None
            consumed_opens += 1

        namespace_match = re.match(r"namespace\s+([A-Za-z_]\w*(?:::[A-Za-z_]\w*)*)\s*\{", line)
        if namespace_match:
            scopes.append(("namespace", namespace_match.group(1)))
            consumed_opens += 1
        else:
            namespace_match = re.match(r"namespace\s+([A-Za-z_]\w*(?:::[A-Za-z_]\w*)*)\s*$", line)
            if namespace_match:
                pending_scope = ("namespace", namespace_match.group(1))

        alias_match = re.match(r"using\s+([A-Za-z_]\w*)\s*=\s*(.+);", line)
        if alias_match:
            alias_name = qualify_name(alias_match.group(1), scopes)
            alias_owner = owner_for_header_declaration(header_stem, alias_match.group(1), entries)
            if alias_owner:
                add_type_owner(owners, alias_name, alias_owner)
            else:
                aliases.append((alias_name, qualified_type_candidates(alias_match.group(2), scopes)))

        typedef_match = re.match(r"typedef\s+(.+?)\s+([A-Za-z_]\w*)\s*;", line)
        if typedef_match:
            alias_name = qualify_name(typedef_match.group(2), scopes)
            alias_owner = owner_for_header_declaration(header_stem, typedef_match.group(2), entries)
            if alias_owner:
                add_type_owner(owners, alias_name, alias_owner)
            else:
                aliases.append((alias_name, qualified_type_candidates(typedef_match.group(1), scopes)))

        type_match = re.match(
            r"(?:template\s*<[^>]+>\s*)?(?:class|struct|enum(?:\s+class)?)\s+(?:[A-Z0-9_]+_API\s+)?([A-Za-z_]\w*)\b",
            line,
        )
        if type_match:
            type_name = type_match.group(1)
            is_forward_declaration = line.endswith(";") and "{" not in line
            if not is_forward_declaration:
                qualified_name = qualify_name(type_name, scopes)
                type_owner = owner_for_header_declaration(header_stem, type_name, entries)
                if type_owner:
                    add_type_owner(owners, qualified_name, type_owner)
                if "{" in line:
                    scopes.append(("type", type_name))
                    consumed_opens += 1
                else:
                    pending_scope = ("type", type_name)

        for _ in range(max(0, line.count("{") - consumed_opens)):
            scopes.append(("other", ""))
        for _ in range(line.count("}")):
            if scopes:
                scopes.pop()


def resolve_alias_owners(owners: dict[str, str], aliases: list[tuple[str, list[str]]]) -> None:
    changed = True
    while changed:
        changed = False
        sorted_owners = sorted(owners.items(), key=lambda item: len(item[0]), reverse=True)
        for alias_name, candidates in aliases:
            if alias_name in owners:
                continue
            for candidate in candidates:
                for type_name, owner in sorted_owners:
                    if contains_type(candidate, type_name):
                        add_type_owner(owners, alias_name, owner)
                        changed = True
                        break
                if alias_name in owners:
                    break


def collect_headers_to_scan(api: dict[str, Any], sfml_include: Path, manual_include: Path) -> list[Path]:
    queue = [sfml_include / item["path"] for item in api["files"]]
    queue.extend(sorted(manual_include.glob("bind_*.hpp")))

    seen: set[Path] = set()
    headers: list[Path] = []
    while queue:
        header = queue.pop(0)
        if header in seen or header.suffix not in {".hpp", ".inl"}:
            continue
        seen.add(header)
        headers.append(header)

        text = header.read_text(encoding="utf-8", errors="ignore")
        for include_path in INCLUDE_RE.findall(text):
            if include_path.startswith("SFML/"):
                dependency = sfml_include / include_path
                if dependency not in seen:
                    queue.append(dependency)

    return headers


def scan_public_header_type_owners(headers: list[Path], entries: dict[str, BindingEntry], owners: dict[str, str]) -> None:

    aliases: list[tuple[str, list[str]]] = []
    for header in headers:
        scan_header_type_owners(header, entries, owners, aliases)
    resolve_alias_owners(owners, aliases)


def build_type_owner_map(api: dict[str, Any], entries: dict[str, BindingEntry], headers: list[Path]) -> dict[str, str]:
    owners: dict[str, str] = {}

    for file_item in api.get("files", []):
        name = f"bind_{Path(file_item['path']).stem}"
        if name not in entries:
            continue
        header_owner = owner_for_header_stem(Path(file_item["path"]).stem, entries)
        if not header_owner:
            continue
        for item in walk_declarations(file_item.get("declarations", [])):
            if item.get("kind") not in TYPE_DECL_KINDS:
                continue
            qualified_name = item.get("qualified_name") or item.get("name")
            if qualified_name:
                add_type_owner(owners, qualified_name, header_owner)

    scan_public_header_type_owners(headers, entries, owners)

    return owners


def is_pointer_or_reference(type_text: str) -> bool:
    return "*" in type_text or "&" in type_text


def type_strings(item: dict[str, Any]) -> list[str]:
    values: list[str] = []

    for base in item.get("base_classes", []):
        if base.get("name"):
            base_name = base["name"]
            values.append(base_name)
            if "::" not in base_name:
                parent_qn = item.get("qualified_name", "")
                if "::" in parent_qn:
                    ns = parent_qn.rsplit("::", 1)[0]
                    values.append(f"{ns}::{base_name}")

    type_info = item.get("type")
    if type_info:
        values.extend([type_info.get("spelling", ""), type_info.get("canonical", "")])

    return_type = item.get("return_type")
    if return_type:
        values.extend([return_type.get("spelling", ""), return_type.get("canonical", "")])

    for param in item.get("parameters", []):
        type_info = param.get("type") or {}
        spelling = clean_cpp_type(type_info.get("spelling", ""))
        canonical = clean_cpp_type(type_info.get("canonical", ""))
        if not is_pointer_or_reference(spelling) and not is_pointer_or_reference(canonical):
            values.extend([spelling, canonical])

    return [clean_cpp_type(value) for value in values if value]


def contains_type(type_text: str, type_name: str) -> bool:
    if not type_text or not type_name:
        return False

    if "<" in type_name:
        return type_name.replace(" ", "") in type_text.replace(" ", "")

    pattern = rf"(?<![A-Za-z0-9_:]){re.escape(type_name)}(?![A-Za-z0-9_:])"
    return re.search(pattern, type_text) is not None


def build_dependency_graph(
    api: dict[str, Any],
    entries: dict[str, BindingEntry],
    owners: dict[str, str],
) -> dict[str, set[str]]:
    graph: dict[str, set[str]] = {name: set() for name in entries}
    sorted_type_owners = sorted(owners.items(), key=lambda item: len(item[0]), reverse=True)

    for name, deps in MANUAL_DEPENDENCIES.items():
        if name not in graph:
            continue
        graph[name].update(dep for dep in deps if dep in graph and dep != name)

    for file_item in api.get("files", []):
        name = f"bind_{Path(file_item['path']).stem}"
        if name not in graph:
            continue

        for item in walk_declarations(file_item.get("declarations", [])):
            if item.get("kind") in {"TYPE_ALIAS_DECL", "TYPEDEF_DECL"}:
                type_info = item.get("type") or {}
                target = clean_cpp_type(type_info.get("canonical") or type_info.get("spelling") or "")
                override = TEMPLATE_SPECIALIZATION_OVERRIDES.get(target)
                if override:
                    for dependency in override.dependencies:
                        owner = owners.get(clean_cpp_type(dependency))
                        if owner and owner != name and owner in graph:
                            graph[name].add(owner)
            for type_text in type_strings(item):
                for type_name, owner in sorted_type_owners:
                    if owner == name or owner not in graph:
                        continue
                    if contains_type(type_text, type_name):
                        graph[name].add(owner)

    return graph


def rank(entry: BindingEntry) -> tuple[int, int, int, str]:
    manual_rank = 0 if entry.manual else 1
    module_rank = MODULE_ORDER.get(entry.module, 99)
    return (manual_rank, module_rank, entry.order_hint, entry.name)


def topological_sort(entries: dict[str, BindingEntry], graph: dict[str, set[str]]) -> tuple[list[str], list[dict[str, Any]]]:
    remaining = {name: set(deps) for name, deps in graph.items()}
    order: list[str] = []
    cycle_breaks: list[dict[str, Any]] = []

    while remaining:
        ready = [name for name, deps in remaining.items() if not deps]
        if ready:
            current = min(ready, key=lambda name: rank(entries[name]))
        else:
            current = min(remaining, key=lambda name: rank(entries[name]))
            cycle_breaks.append({"entry": current, "remaining_dependencies": sorted(remaining[current])})

        order.append(current)
        remaining.pop(current)
        for deps in remaining.values():
            deps.discard(current)

    return order, cycle_breaks


def input_hash(api_path: Path, entries: dict[str, BindingEntry]) -> str:
    digest = hashlib.sha256()
    digest.update(f"schema={SCHEMA_VERSION};cache={ORDER_CACHE_VERSION}".encode())
    digest.update(api_path.read_bytes())
    digest.update(
        repr(
            sorted(
                (name, tuple(sorted(dependencies)))
                for name, dependencies in MANUAL_DEPENDENCIES.items()
            )
        ).encode()
    )
    digest.update(
        repr(
            sorted(
                (name, tuple(sorted(override.dependencies)))
                for name, override in TEMPLATE_SPECIALIZATION_OVERRIDES.items()
            )
        ).encode()
    )
    for entry in sorted(entries.values(), key=lambda item: item.name):
        digest.update(
            json.dumps(
                {
                    "name": entry.name,
                    "include": entry.include_path,
                    "source": entry.source_path,
                    "header": entry.header_path,
                    "module": entry.module,
                    "manual": entry.manual,
                },
                sort_keys=True,
            ).encode()
        )
    return digest.hexdigest()


def save_cached_order(
    cache_path: Path,
    digest: str,
    order: list[str],
    graph: dict[str, set[str]],
    cycle_breaks: list[dict[str, Any]],
) -> None:
    cache_path.parent.mkdir(parents=True, exist_ok=True)
    write_text_if_changed(cache_path,
        json.dumps(
            {
                "schema_version": SCHEMA_VERSION,
                "order_cache_version": ORDER_CACHE_VERSION,
                "input_hash": digest,
                "order": order,
                "dependencies": {name: sorted(deps) for name, deps in sorted(graph.items())},
                "cycle_breaks": cycle_breaks,
            },
            ensure_ascii=False,
            indent=2,
        ),
        encoding="utf-8",
    )


def cmake_list(paths: list[str]) -> str:
    if not paths:
        return ""
    return "\n".join(f'    "{path}"' for path in paths)


def collect_header_paths(
    project_root: Path,
    entries: dict[str, BindingEntry],
    order: list[str],
    excluded_headers: set[str] | None = None,
) -> list[str]:
    excluded_headers = excluded_headers or set()
    seen: set[str] = set()
    headers: list[str] = []

    for path in sorted((project_root / "include").glob("*.hpp")) + sorted((project_root / "include").glob("*.inl")):
        header = rel(path, project_root)
        if header in excluded_headers:
            continue
        headers.append(header)
        seen.add(header)

    for name in order:
        header = entries[name].header_path
        if header not in seen:
            headers.append(header)
            seen.add(header)

    return headers


def render_outputs(
    cmake_project_root: Path,
    order: list[str],
    entries: dict[str, BindingEntry],
    cmake_template: Path,
    source_template: Path,
    public_header_template: Path,
    cmake_output: Path,
    source_output: Path,
    public_header_output: Path,
    project_name: str,
    target_name: str,
    module_name: str,
) -> None:
    sources = [entries[name].source_path for name in order]
    entry_source = rel(source_output, cmake_project_root)
    public_header = rel(public_header_output, cmake_project_root)
    headers = collect_header_paths(cmake_project_root, entries, order, {public_header})
    includes = "\n".join(f'#include "{entries[name].include_path}"' for name in order)
    bind_calls = "\n".join(
        f"#if {BINDING_PLATFORM_GUARDS[name]}\n    {name}(lua);\n#endif"
        if name in BINDING_PLATFORM_GUARDS else f"    {name}(lua);"
        for name in order
    )

    write_text_if_changed(cmake_output,
        cmake_template.read_text(encoding="utf-8").format(
            project_name=project_name,
            target_name=target_name,
            module_name=module_name,
            binding_sources=cmake_list(sources),
            binding_headers=cmake_list(headers),
            entry_source=entry_source,
            public_header=public_header,
        ),
        encoding="utf-8",
    )

    public_header_output.parent.mkdir(parents=True, exist_ok=True)
    write_text_if_changed(public_header_output,
        public_header_template.read_text(encoding="utf-8").format(
            module_name=module_name,
        ),
        encoding="utf-8",
    )

    source_output.parent.mkdir(parents=True, exist_ok=True)
    write_text_if_changed(source_output,
        source_template.read_text(encoding="utf-8").format(
            module_name=module_name,
            includes=includes,
            bind_calls=bind_calls,
        ),
        encoding="utf-8",
    )



def generate_build_files(api: dict[str, Any], source_root: Path, sfml_include: Path, staging: Path) -> None:
    output_root = staging / "LuaSF"
    copy_support_sources(source_root, output_root, staging / "LuaGlue")
    write_callback_codec_manifest(output_root / "callback_codecs.json")
    entries = discover_entries(api, output_root)
    headers = collect_headers_to_scan(api, sfml_include, source_root / "include")
    graph = build_dependency_graph(api, entries, build_type_owner_map(api, entries, headers))
    order, cycle_breaks = topological_sort(entries, graph)
    digest = input_hash(output_root / "sfml_api.json", entries)
    save_cached_order(output_root / "binding_order.json", digest, order, graph, cycle_breaks)
    render_outputs(
        cmake_project_root=output_root,
        order=order,
        entries=entries,
        cmake_template=source_root / "CMakeLists.txt.in",
        source_template=source_root / "LuaSF.cpp.in",
        public_header_template=source_root / "LuaSF.hpp.in",
        cmake_output=output_root / "CMakeLists.txt",
        source_output=output_root / "LuaSF.cpp",
        public_header_output=output_root / "include/LuaSF.hpp",
        project_name="LuaSF", target_name="LuaSF", module_name="LuaSF",
    )
    print(f"Generated {len(order)} ordered binding units in {output_root}")
