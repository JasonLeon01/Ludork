from __future__ import annotations

import argparse
import json
import pathlib
import re

from .json_utils import strict_json
from .material_parameters import material_parameter_declarations
from .path_utils import is_link
from .resource_constants import (
    ASSET_GROUP, ASSET_PATH_PREFIX, DATA_EXTENSION, DATA_GROUP, DATA_PATH_PREFIX,
    PACKAGE_EXTENSION,
)
from .ui_schema import (
    CURVE_TYPES, FIELDS, MATERIAL_WIDTHS, MIN_ITEMS, OBJECTS,
    RANGES, REFERENCES, REQUIRED_IF, TRACKS,
)
from .ui_control_registry import UiControlRegistry, load_registry
from .ui_property_values import (
    FLOAT32_MAX,
    INT32_MAX,
    UiAssetError,
    _float_number,
    _pair,
    _validate_range,
    _validate_property_type,
)


ASSETS_RELATIVE_PATH = pathlib.Path(DATA_GROUP) / "UI"
ALLOWED = {name: set(fields) for name, fields in FIELDS.items()}


def _load_json(path: pathlib.Path) -> dict[str, object]:
    try:
        value = strict_json(path.read_text(encoding="utf-8-sig"))
    except (OSError, ValueError) as exception:
        raise UiAssetError(f"Invalid JSON file: {path}: {exception}") from exception
    if not isinstance(value, dict):
        raise UiAssetError(f"JSON root must be an object: {path}")
    return value


def _validate_asset_key(value: object, label: str) -> str:
    if not isinstance(value, str) or not value:
        raise UiAssetError(f"{label} must be a non-empty UI asset key")
    if value.strip() != value or "\\" in value:
        raise UiAssetError(
            f"{label} must use a canonical UI asset key with forward slashes"
        )
    key = pathlib.PurePosixPath(value)
    if (
        key.is_absolute()
        or pathlib.PureWindowsPath(value).is_absolute()
        or key.as_posix() != value
        or value.endswith("/")
        or any(part in {"", ".", ".."} for part in value.split("/"))
        or ":" in value
    ):
        raise UiAssetError(f"{label} must be a relative UI asset key")
    if "." in key.name:
        raise UiAssetError(f"{label} must not include an extension")
    prefixes = (
        ASSET_GROUP,
        "UI",
        ASSETS_RELATIVE_PATH.as_posix(),
    )
    if any(value == prefix or value.startswith(prefix + "/") for prefix in prefixes):
        raise UiAssetError(
            f"{label} must be relative to Data/UI without a prefix"
        )
    return value


def _asset_key_from_path(
    path: pathlib.Path,
    assets_root: pathlib.Path,
) -> str:
    relative = path.relative_to(assets_root).with_suffix("")
    return _validate_asset_key(
        pathlib.PurePosixPath(*relative.parts).as_posix(),
        str(path),
    )


def _reject_unknown_fields(
    value: dict[str, object],
    allowed: set[str] | dict[str, str],
    label: str,
) -> None:
    unknown = sorted(value.keys() - allowed)
    if unknown:
        raise UiAssetError(f"{label} has unknown field {unknown[0]}")


def _safe_project_path(
    project_root: pathlib.Path,
    relative_value: str,
    label: str,
) -> pathlib.Path:
    relative = pathlib.PurePosixPath(relative_value.replace("\\", "/"))
    if relative.is_absolute() or ".." in relative.parts:
        raise UiAssetError(f"{label} must be a project-relative path")
    path = (project_root / pathlib.Path(*relative.parts)).resolve()
    try:
        path.relative_to(project_root)
    except ValueError as exception:
        raise UiAssetError(f"{label} escapes the project directory") from exception
    return path


def _game_asset_path(
    project_root: pathlib.Path,
    value: str,
    label: str,
) -> tuple[pathlib.Path, pathlib.PurePosixPath]:
    prefix = ASSET_PATH_PREFIX
    if value != value.strip() or "\\" in value or not value.startswith(prefix):
        raise UiAssetError(f"{label} must use a canonical /Game/Assets/ path")
    relative_text = value[len(prefix) :]
    relative = pathlib.PurePosixPath(relative_text)
    if (
        relative.is_absolute()
        or str(relative) != relative_text
        or not relative.suffix
        or not relative.parts
        or relative.parts[0].casefold().endswith(PACKAGE_EXTENSION)
        or any(part in {"", ".", ".."} or "\0" in part for part in relative.parts)
    ):
        raise UiAssetError(f"{label} must use a canonical /Game/Assets/ path")
    path = _safe_project_path(
        project_root,
        str(pathlib.PurePosixPath(ASSET_GROUP, relative)),
        label,
    )
    return path, relative


def _is_exact_case_file(
    project_root: pathlib.Path,
    relative: pathlib.PurePosixPath,
) -> bool:
    current = project_root
    for part in relative.parts:
        if not current.is_dir():
            return False
        match = next((child for child in current.iterdir() if child.name == part), None)
        if match is None or is_link(match):
            return False
        current = match
    return current.is_file()


def _require_asset(project_root: pathlib.Path, value: str, label: str, *, shader: bool = False) -> None:
    _, relative = _game_asset_path(project_root, value, label)
    if shader and relative.parts[0] != "Shaders":
        raise UiAssetError(f"{label} must use a canonical /Game/Assets/Shaders/ path")
    if not _is_exact_case_file(project_root, pathlib.PurePosixPath(ASSET_GROUP, relative)):
        raise UiAssetError(f"{label} resource was not found: {value}")


def _source_data(
    project_root: pathlib.Path, source: pathlib.PurePosixPath, expected: str | None, label: str
) -> dict:
    if not _is_exact_case_file(project_root, source):
        raise UiAssetError(f"{label} source JSON was not found: {source}")
    data = _load_json(project_root / source)
    if expected and data.get("type") != expected:
        raise UiAssetError(f"{label} must reference a {expected}: {source}")
    return data


def _validate_property_reference(
    project_root: pathlib.Path,
    registry: UiControlRegistry,
    control_id: str,
    property_id: str,
    value: object,
    label: str,
) -> dict[str, dict] | None:
    if not isinstance(value, str) or value == "":
        return
    section = REFERENCES.get(property_id)
    if section is None:
        return
    if value.strip() != value or "\\" in value or "\0" in value:
        raise UiAssetError(f"{label} must use a canonical resource path")
    if section in ("asset", "shader"):
        _require_asset(project_root, value, label, shader=section == "shader")
        return
    key = pathlib.PurePosixPath(value)
    if (not key.parts or key.is_absolute() or str(key) != value or ":" in value
            or any(part in {".", ".."} for part in key.parts)):
        raise UiAssetError(f"{label} must be a project-relative path")
    if section == "material":
        if (
            not value.startswith(f"{DATA_PATH_PREFIX}Materials/")
            or key.suffix != DATA_EXTENSION
            or any(ord(c) < 32 for c in value)
        ):
            raise UiAssetError(f"{label} must reference an existing Data/Materials/*.json file")
        data = _source_data(project_root, key, "material", label)
        try:
            return material_parameter_declarations(data, label)
        except ValueError as error:
            raise UiAssetError(str(error)) from error
    if "." in key.name or value.startswith((f"{section}/", f"Data.{section}.")):
        raise UiAssetError(f"{label} must use a canonical {section} key without an extension")
    relative = pathlib.PurePosixPath(DATA_PATH_PREFIX, section, key)
    source = relative.with_suffix(DATA_EXTENSION)
    expected = CURVE_TYPES.get(property_id)
    if section == "Particles":
        expected = "particle"
    elif section == "TextConfigs" and (text_kind := registry.text_kind(control_id)):
        expected = text_kind + "TextConfig"
    _source_data(project_root, source, expected, label)


def _validate_material_parameters(
    project_root: pathlib.Path, properties: dict, declarations: dict[str, dict] | None, label: str
) -> None:
    overrides = properties.get("materialParameters")
    if not isinstance(overrides, dict) or not overrides:
        return
    if declarations is None:
        raise UiAssetError(f"{label} requires an existing material")
    for name, value in overrides.items():
        source = f"{label}.{name}"
        parameter = declarations.get(name)
        if parameter is None:
            raise UiAssetError(f"{source} is not declared by {properties['material']}")
        kind = parameter.get("type")
        if kind == "texture":
            _validate_property_type(value, "string", source)
            if value:
                _require_asset(project_root, value, source)
        elif kind == "bool":
            _validate_property_type(value, "bool", source)
        else:
            width = MATERIAL_WIDTHS.get(kind) if isinstance(kind, str) else None
            if width is None or (width > 1 and (not isinstance(value, list) or len(value) != width)):
                raise UiAssetError(f"{source} must match {kind}")
            low = _float_number(parameter.get("min", -FLOAT32_MAX), source)
            high = _float_number(parameter.get("max", FLOAT32_MAX), source)
            if kind == "color":
                low, high = max(low, 0), min(high, 1)
            for item in (value,) if width == 1 else value:
                _validate_range(_float_number(item, source), (low, high), source)


def _validate_record(value: object, kind: str, label: str) -> None:
    if not isinstance(value, dict):
        raise UiAssetError(f"{label} must be an object")
    fields = OBJECTS[kind]
    _reject_unknown_fields(value, fields, label)
    for field, rule in fields.items():
        item = value.get(field)
        source = f"{label}.{field}"
        if rule in OBJECTS:
            _validate_record(item, rule, source)
        elif rule == "unitPair":
            _pair(item, source)
            _validate_range(item, (0, 1), source)
        elif rule == "dimension":
            if not 0 < _float_number(item, source) <= INT32_MAX:
                raise UiAssetError(f"{source} must be positive and not exceed {INT32_MAX}")
        elif rule == "nonempty":
            if not isinstance(item, str) or not item.strip():
                raise UiAssetError(f"{source} must be a non-empty string")
        else:
            _validate_property_type(item, rule, source)
    if kind == "anchor" and any(a > b for a, b in zip(value["min"], value["max"])):
        raise UiAssetError(f"{label}.min must not exceed max")


def _validate_node(
    node: object,
    path: str,
    root: bool,
    parent: dict[str, object] | None,
    project_root: pathlib.Path,
    names: set[str],
    asset_references: list[str],
    registry: UiControlRegistry | None,
) -> None:
    if not isinstance(node, dict):
        raise UiAssetError(f"{path} must be an object")
    _reject_unknown_fields(node, ALLOWED["node"], path)
    name = node.get("name")
    if not isinstance(name, str) or not name.strip():
        raise UiAssetError(f"{path}.name must be a non-empty string")
    if name in names:
        raise UiAssetError(f"Duplicate node name: {name}")
    names.add(name)
    control_id = node.get("controlId")
    if not isinstance(control_id, str) or not control_id:
        raise UiAssetError(f"{path}.controlId must be a non-empty string")
    if (
        not control_id.startswith("Project:")
        and re.fullmatch(r"[A-Za-z_]\w*(?:\.[A-Za-z_]\w*)+", control_id) is None
    ):
        raise UiAssetError(f"{path}.controlId must be a canonical native class path")
    properties = node.get("properties")
    if not isinstance(properties, dict):
        raise UiAssetError(f"{path}.properties must be an object")
    children = node.get("children")
    if not isinstance(children, list):
        raise UiAssetError(f"{path}.children must be an array")
    if root:
        if "slot" in node:
            raise UiAssetError(f"{path} root must not declare slot")
    else:
        slot = node.get("slot")
        if not isinstance(slot, dict):
            raise UiAssetError(f"{path}.slot must be an object")
        slot_type = None if parent is None else parent.get("slotType")
        if registry is None:
            if slot:
                _validate_record(slot, "canvasSlot", f"{path}.slot")
        elif slot_type == "canvas":
            _validate_record(slot, "canvasSlot", f"{path}.slot")
        elif slot_type == "list":
            if slot:
                raise UiAssetError(f"{path}.slot must be empty under ListView")
        else:
            raise UiAssetError(f"{path} parent does not provide a valid Slot type")

    descriptor: dict[str, object]
    if control_id.startswith("Project:"):
        reference = _validate_asset_key(
            control_id.removeprefix("Project:"),
            f"{path}.controlId",
        )
        asset_references.append(reference)
        if properties or children:
            raise UiAssetError(
                f"{path} nested asset cannot override properties or children"
            )
        descriptor = {
            "controlId": control_id,
            "source": "project",
            "childPolicy": "none",
            "slotType": None,
            "properties": [],
        }
    elif registry is None:
        descriptor = {"source": "system", "childPolicy": "multiple", "properties": []}
    else:
        descriptor = registry.control_lookup.get(control_id, {})
        if not descriptor:
            raise UiAssetError(f"{path} has unknown controlId {control_id}")
        property_descriptors = descriptor.get("properties")
        if not isinstance(property_descriptors, list):
            raise UiAssetError(f"{control_id} has invalid property descriptors")
        property_lookup = {
            str(property_data["id"]): property_data
            for property_data in property_descriptors
            if isinstance(property_data, dict)
        }
        declarations = None
        for property_id, property_value in properties.items():
            property_data = property_lookup.get(property_id)
            if property_data is None:
                raise UiAssetError(
                    f"{path}.properties.{property_id} is an unknown property"
                )
            if property_data.get("editorOnly") is True:
                raise UiAssetError(f"{path}.properties.{property_id} is editor-only")
            _validate_property_type(
                property_value,
                str(property_data["type"]),
                f"{path}.properties.{property_id}",
                property_data["limits"],
            )
            minimum = MIN_ITEMS.get(f"{control_id}.{property_id}")
            if minimum and isinstance(property_value, list) and len(property_value) < minimum:
                raise UiAssetError(f"{path}.properties.{property_id} must contain at least {minimum} items")
            parameters = _validate_property_reference(
                project_root,
                registry,
                control_id,
                property_id,
                property_value,
                f"{path}.properties.{property_id}",
            )
            if parameters is not None:
                declarations = parameters
        for property_id, property_data in property_lookup.items():
            if (
                property_data.get("editorOnly") is not True
                and property_data.get("required") is True
                and property_id not in properties
            ):
                raise UiAssetError(
                    f"{path}.properties.{property_id} is required"
                )
        for required, condition in REQUIRED_IF.items():
            if properties.get(condition) is True and not properties.get(required):
                raise UiAssetError(f"{path}.properties.{required} is required when {condition} is true")
        if control_id == "Engine.CharacterView":
            _validate_material_parameters(project_root, properties, declarations, f"{path}.properties.materialParameters")
    editor = node.get("editor")
    if "editor" in node:
        if not isinstance(editor, dict):
            raise UiAssetError(f"{path}.editor must be an object")
        _reject_unknown_fields(editor, ALLOWED["editor"], f"{path}.editor")
        if descriptor.get("source") == "project" and editor:
            raise UiAssetError(f"{path} nested asset cannot override editor data")
        has_preview_text = "previewText" in editor
        preview_text = editor.get("previewText")
        if has_preview_text and not isinstance(preview_text, str):
            raise UiAssetError(f"{path}.editor.previewText must be a string")
        preview_property = next(
            (
                property_data
                for property_data in descriptor.get("properties", [])
                if isinstance(property_data, dict)
                and property_data.get("id") == "previewText"
                and property_data.get("editorOnly") is True
            ),
            None,
        )
        if has_preview_text and preview_property is None and registry is not None:
            raise UiAssetError(
                f"{path}.editor.previewText is only valid on text controls"
            )
        if has_preview_text and preview_property is not None:
            _validate_property_type(
                preview_text,
                str(preview_property["type"]),
                f"{path}.editor.previewText",
                preview_property["limits"],
            )
    child_policy = descriptor.get("childPolicy")
    if child_policy == "none" and children:
        raise UiAssetError(f"{path} control cannot contain children")
    if (child_policy == "single" or control_id == "Engine.WrapBox") and len(children) > 1:
        raise UiAssetError(f"{path} control accepts only one child")
    if child_policy not in {"none", "single", "multiple"}:
        raise UiAssetError(f"{path} has an invalid child policy")
    for index, child in enumerate(children):
        _validate_node(
            child,
            f"{path}.children[{index}]",
            False,
            descriptor,
            project_root,
            names,
            asset_references,
            registry,
        )


def _reference_nodes(node: dict[str, object]) -> list[dict[str, object]]:
    result = [node]
    control_id = str(node["controlId"])
    if control_id != "Engine.WrapBox" and not control_id.startswith("Project:"):
        for child in node["children"]:
            result.extend(_reference_nodes(child))
    return result


def _validate_animation_track(
    value: object,
    label: str,
    duration: float,
    track: str,
) -> None:
    if not isinstance(value, list) or not value:
        raise UiAssetError(f"{label} must contain at least one key")
    previous = -1.0
    for index, key_value in enumerate(value):
        key_label = f"{label}[{index}]"
        if not isinstance(key_value, dict):
            raise UiAssetError(f"{key_label} must be an object")
        _reject_unknown_fields(key_value, ALLOWED["animationKey"], key_label)
        time = _float_number(key_value.get("time"), f"{key_label}.time")
        if time < 0.0 or time > duration or time <= previous:
            raise UiAssetError(
                f"{key_label}.time must be strictly ordered within duration"
            )
        previous = time
        item = key_value.get("value")
        _validate_property_type(item, TRACKS[track], f"{key_label}.value")
        if track in RANGES:
            _validate_range(item, RANGES[track], f"{key_label}.value")


def _validate_animations(
    value: object,
    label: str,
    node_names: set[str],
) -> None:
    if value is None:
        return
    if not isinstance(value, list):
        raise UiAssetError(f"{label} must be an array")
    bindings: set[tuple[str | None, str]] = set()
    for index, animation_value in enumerate(value):
        animation_label = f"{label}[{index}]"
        if not isinstance(animation_value, dict):
            raise UiAssetError(f"{animation_label} must be an object")
        _reject_unknown_fields(animation_value, ALLOWED["animation"], animation_label)
        name = animation_value.get("name")
        if not isinstance(name, str) or not name.strip():
            raise UiAssetError(f"{animation_label}.name must be non-empty")
        if "target" not in animation_value:
            raise UiAssetError(f"{animation_label}.target is required")
        target = animation_value.get("target")
        if target is not None and (
            not isinstance(target, str) or not target or target not in node_names
        ):
            raise UiAssetError(
                f"{animation_label}.target must name a local UI node or be null"
            )
        binding = (target, name)
        if binding in bindings:
            raise UiAssetError(
                f"{animation_label} duplicates an animation name and target"
            )
        bindings.add(binding)
        duration = _float_number(
            animation_value.get("duration"), f"{animation_label}.duration"
        )
        if duration <= 0.0:
            raise UiAssetError(f"{animation_label}.duration must be positive")
        if "pivot" in animation_value:
            pivot = _pair(animation_value["pivot"], f"{animation_label}.pivot")
            if any(component < 0.0 or component > 1.0 for component in pivot):
                raise UiAssetError(f"{animation_label}.pivot must stay within 0..1")
        tracks = animation_value.get("tracks")
        if not isinstance(tracks, dict):
            raise UiAssetError(f"{animation_label}.tracks must be an object")
        _reject_unknown_fields(
            tracks, ALLOWED["animationTrack"], f"{animation_label}.tracks"
        )
        for track, keys in tracks.items():
            _validate_animation_track(
                keys,
                f"{animation_label}.tracks.{track}",
                duration,
                track,
            )


def _validate_asset(
    path: pathlib.Path,
    value: dict[str, object],
    project_root: pathlib.Path,
    registry: UiControlRegistry | None,
) -> list[str]:
    _reject_unknown_fields(value, ALLOWED["asset"], str(path))
    if value.get("type") != "uiAsset":
        raise UiAssetError(f"UI asset type must be uiAsset: {path}")
    for field in ("designSize", "palette"):
        _validate_record(value.get(field), field, f"{path}.{field}")
    references: list[str] = []
    node_names: set[str] = set()
    _validate_node(
        value.get("root"),
        f"{path}.root",
        True,
        None,
        project_root,
        node_names,
        references,
        registry,
    )
    animation_targets = {
        str(node["name"]) for node in _reference_nodes(value["root"])
    }
    _validate_animations(value.get("animations"), f"{path}.animations", animation_targets)
    return references


def _validate_reference_graph(
    references: dict[str, list[str]],
    exposed_assets: set[str],
) -> None:
    states: dict[str, int] = {}
    stack: list[str] = []

    def visit(asset_key: str) -> None:
        state = states.get(asset_key, 0)
        if state == 2:
            return
        if state == 1:
            start = stack.index(asset_key)
            cycle = " -> ".join([*stack[start:], asset_key])
            raise UiAssetError(f"UI asset cycle: {cycle}")
        states[asset_key] = 1
        stack.append(asset_key)
        for target in references[asset_key]:
            chain = " -> ".join([*stack, target])
            if target not in references:
                raise UiAssetError(f"Missing nested UI asset reference: {chain}")
            if target not in exposed_assets:
                raise UiAssetError(f"Nested UI asset is not exposed: {chain}")
            visit(target)
        stack.pop()
        states[asset_key] = 2

    for asset_key in references:
        visit(asset_key)


def validate_assets(
    project_root: pathlib.Path,
    registry: UiControlRegistry | pathlib.Path | None = None,
    *,
    structure_only: bool = False,
) -> None:
    root = project_root.expanduser().resolve()
    if not structure_only:
        if registry is None:
            from .preview import ensure_preview

            registry = ensure_preview(root).registry
        elif isinstance(registry, pathlib.Path):
            registry = load_registry(registry)
    else:
        registry = None
    assets_root = root / ASSETS_RELATIVE_PATH
    references: dict[str, list[str]] = {}
    exposed_assets: set[str] = set()
    if assets_root.is_dir():
        candidates = sorted(
            path
            for path in assets_root.rglob("*")
            if path.is_file()
            and (path.suffix.lower() == DATA_EXTENSION or path.name.lower() == DATA_EXTENSION)
        )
        for path in candidates:
            if (path.suffix.lower() == DATA_EXTENSION and path.suffix != DATA_EXTENSION) or (
                path.name.lower() == DATA_EXTENSION and path.name != DATA_EXTENSION
            ):
                raise UiAssetError(
                    f"UI asset file extension must be lowercase .json: {path}"
                )
            asset_key = _asset_key_from_path(path, assets_root)
            if asset_key in references:
                raise UiAssetError(f"Duplicate UI asset key: {asset_key}")
            value = _load_json(path)
            references[asset_key] = _validate_asset(
                path,
                value,
                root,
                registry,
            )
            palette = value["palette"]
            if isinstance(palette, dict) and palette["exposed"] is True:
                exposed_assets.add(asset_key)
    _validate_reference_graph(references, exposed_assets)


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="ludork-toolchain assets ui-assets")
    operations = parser.add_subparsers(dest="operation", required=True)
    validate_parser = operations.add_parser("validate")
    validate_parser.add_argument("project_root", type=pathlib.Path)
    validate_parser.add_argument("--registry", type=pathlib.Path)
    validate_parser.add_argument("--structure-only", action="store_true")
    generate_parser = operations.add_parser("generate")
    generate_parser.add_argument("project_root", type=pathlib.Path)
    generate_parser.add_argument("--check", action="store_true")
    manifest_parser = operations.add_parser("manifest")
    manifest_parser.add_argument("project_root", type=pathlib.Path)
    parsed = parser.parse_args(arguments)
    try:
        if parsed.operation == "manifest":
            from .ui_asset_generation import generation_manifest

            print(json.dumps(generation_manifest(parsed.project_root), ensure_ascii=False))
            return 0
        if parsed.operation == "generate":
            from .ui_asset_generation import generate_assets

            changes = generate_assets(parsed.project_root, check=parsed.check)
            if parsed.check and changes:
                print("Generated UI code is out of date:")
                for path in changes:
                    print(path)
                return 1
            print(
                f"Generated UI code updated ({len(changes)} files)"
                if changes
                else "Generated UI code is up to date"
            )
            return 0
        validate_assets(
            parsed.project_root, parsed.registry, structure_only=parsed.structure_only
        )
        print(
            "UI asset structure is valid; native validation is pending"
            if parsed.structure_only
            else "UI assets are valid"
        )
    except UiAssetError as exception:
        parser.exit(1, f"{exception}\n")
    return 0
