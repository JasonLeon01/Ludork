from __future__ import annotations

import math

from . import runtime_formats as formats
from .binary_archive import MemoryWriter


def encode_data(value: object) -> bytes:
    output = MemoryWriter(formats.MAX_DATA_SIZE)

    def encode(item: object, depth: int) -> None:
        if depth > formats.DATA_MAXIMUM_DEPTH:
            raise ValueError("Binary data exceeds the maximum nesting depth")
        if item is None:
            output.write_byte(formats.DATA_NULL_TAG)
        elif isinstance(item, bool):
            output.write_byte(formats.DATA_TRUE_TAG if item else formats.DATA_FALSE_TAG)
        elif isinstance(item, int):
            if not -(1 << 63) <= item < (1 << 63):
                raise ValueError("Binary data integer is outside int64 range")
            output.write(formats.DATA_INTEGER, formats.DATA_INTEGER_TAG, item)
        elif isinstance(item, float):
            if not math.isfinite(item):
                raise ValueError("Binary data floating-point value must be finite")
            output.write(formats.DATA_FLOAT, formats.DATA_FLOAT_TAG, item)
        elif isinstance(item, str):
            output.write_byte(formats.DATA_STRING_TAG)
            output.write_string(item)
        elif isinstance(item, list):
            output.write_byte(formats.DATA_ARRAY_TAG)
            output.write_count(len(item))
            for child in item:
                encode(child, depth + 1)
        elif isinstance(item, dict):
            output.write_byte(formats.DATA_MAP_TAG)
            output.write_count(len(item))
            entries = []
            for key, child in item.items():
                if not isinstance(key, str):
                    raise ValueError("Binary data map keys must be strings")
                entries.append((key.encode("utf-8"), child))
            for key, child in sorted(entries, key=lambda entry: entry[0]):
                output.write_string(key)
                encode(child, depth + 1)
        else:
            raise ValueError(f"Unsupported binary data value: {type(item).__name__}")

    encode(value, 0)
    return bytes(output.buffer)
