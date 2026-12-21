from __future__ import annotations

from .ui_schema import MATERIAL_WIDTHS


def material_parameter_declarations(value: dict, source: str) -> dict[str, dict]:
    parameters = value.get("parameters")
    if not isinstance(parameters, list):
        raise ValueError(f"{source}.parameters must be an array")
    declarations = {}
    for index, entry in enumerate(parameters):
        label = f"{source}.parameters[{index}]"
        if not isinstance(entry, dict):
            raise ValueError(f"{label} must be an object")
        identifier = entry.get("id")
        if not isinstance(identifier, str) or not identifier or identifier in declarations:
            raise ValueError(f"{label}.id must be a non-empty unique string")
        kind = entry.get("type")
        if not isinstance(kind, str) or (kind not in MATERIAL_WIDTHS and kind not in ("bool", "texture")):
            raise ValueError(f"{label}.type is not a material parameter type")
        if "default" not in entry:
            raise ValueError(f"{label}.default is required")
        declarations[identifier] = entry
    return declarations
