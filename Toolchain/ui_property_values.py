from __future__ import annotations

import math

from .ui_schema import TYPES

INT32_MIN = -(2**31)
INT32_MAX = 2**31 - 1
UINT32_MAX = 2**32 - 1
FLOAT32_MAX = 3.4028234663852886e38
INTEGER_BOUNDS = {"int": (INT32_MIN, INT32_MAX), "uint": (0, UINT32_MAX), "byte": (0, 255)}


class UiAssetError(RuntimeError):
    pass


def _finite_number(value: object, label: str) -> float:
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise UiAssetError(f"{label} must be a finite number")
    try:
        number = float(value)
    except OverflowError as exception:
        raise UiAssetError(f"{label} must be a finite number") from exception
    if not math.isfinite(number):
        raise UiAssetError(f"{label} must be a finite number")
    return number


def _float_number(value: object, label: str) -> float:
    number = _finite_number(value, label)
    if number < -FLOAT32_MAX or number > FLOAT32_MAX:
        raise UiAssetError(f"{label} is outside the float range")
    return number


def _pair(value: object, label: str) -> tuple[float, float]:
    if not isinstance(value, list) or len(value) != 2:
        raise UiAssetError(f"{label} must be a two-item array")
    return (
        _float_number(value[0], f"{label}[0]"),
        _float_number(value[1], f"{label}[1]"),
    )


def _integer(value: object, label: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int):
        raise UiAssetError(f"{label} must be an integer")
    return value


def _validate_json_value(value: object, label: str) -> None:
    if value is None or isinstance(value, (str, bool)):
        return
    if isinstance(value, (int, float)):
        _finite_number(value, label)
    elif isinstance(value, list):
        for index, item in enumerate(value):
            _validate_json_value(item, f"{label}[{index}]")
    elif isinstance(value, dict):
        for key, item in value.items():
            if not isinstance(key, str):
                raise UiAssetError(f"{label} must use string keys")
            _validate_json_value(item, f"{label}.{key}")
    else:
        raise UiAssetError(f"{label} must contain only JSON data")


def _validate_scalar(value: object, kind: str, label: str) -> None:
    if kind == "float":
        _float_number(value, label)
    elif kind in INTEGER_BOUNDS:
        low, high = INTEGER_BOUNDS[kind]
        if not low <= _integer(value, label) <= high:
            raise UiAssetError(f"{label} must be between {low} and {high}")
    elif not ((kind == "bool" and isinstance(value, bool))
              or (kind == "string" and isinstance(value, str))):
        raise UiAssetError(f"{label} must be a {kind}")


def _validate_bounds(bounds: object, value_type: str, label: str) -> None:
    rule = TYPES.get(value_type, {})
    kind = rule.get("element", rule.get("kind"))
    if kind == "surface":
        kind = "float"
    if kind != "float" and kind not in INTEGER_BOUNDS:
        raise UiAssetError(f"{label} is not supported for {value_type}")
    if not isinstance(bounds, list) or len(bounds) != 2:
        raise UiAssetError(f"{label} must contain two bounds")
    low, high = (_float_number(bound, label) for bound in bounds)
    if low > high:
        raise UiAssetError(f"{label} minimum exceeds maximum")
    if kind in INTEGER_BOUNDS:
        minimum, maximum = INTEGER_BOUNDS[kind]
        if not low.is_integer() or not high.is_integer() or low < minimum or high > maximum:
            raise UiAssetError(f"{label} requires {kind} bounds")


def _validate_range(value: object, bounds: list[float] | tuple[float, float], label: str) -> None:
    low, high = bounds
    for component in value if isinstance(value, list) else (value,):
        if not low <= _finite_number(component, label) <= high:
            raise UiAssetError(f"{label} must be between {low:g} and {high:g}")


def _validate_property_type(
    value: object,
    value_type: str,
    label: str,
    limits: dict[str, list[float]] | None = None,
) -> None:
    rule = TYPES.get(value_type)
    if rule is None:
        raise UiAssetError(f"{label} uses unsupported property type {value_type}")
    if value is None and rule.get("nullable"):
        return
    kind = rule["kind"]
    if kind == "enum":
        if value not in rule["values"]:
            raise UiAssetError(f"{label} must name a {value_type} member")
    elif kind == "surface":
        if not isinstance(value, dict):
            raise UiAssetError(f"{label} must be a surface properties object")
        for field, item in value.items():
            if not limits or field not in limits:
                raise UiAssetError(f"{label} has unknown surface property {field}")
            _float_number(item, f"{label}.{field}")
            _validate_range(item, limits[field], f"{label}.{field}")
    elif kind == "dictionary":
        if not isinstance(value, dict):
            raise UiAssetError(f"{label} must be a string-keyed dictionary")
        _validate_json_value(value, label)
    elif kind == "array":
        if not isinstance(value, list) or ("length" in rule and len(value) != rule["length"]):
            raise UiAssetError(f"{label} must be a {value_type} array")
        for index, item in enumerate(value):
            _validate_scalar(item, rule["element"], f"{label}[{index}]")
    else:
        _validate_scalar(value, kind, label)
    if limits and "value" in limits:
        _validate_range(value, limits["value"], label)
