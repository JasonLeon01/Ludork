"""Read XP/VX Marshal 4.8 records as data, without instantiating Ruby classes."""

import base64
import io
import math
import os
import struct
import zlib
from pathlib import Path
from typing import Any

_MAX_FILE = 64 * 1024 * 1024
_MAX_EXPANDED = 128 * 1024 * 1024
_MAX_SCRIPTS = 64 * 1024 * 1024
_MAX_DEPTH = 100
_ENCODINGS = {
    "utf-8": "utf-8-sig",
    "us-ascii": "ascii",
    "gbk": "cp936",
    "gb2312": "cp936",
    "gb18030": "gb18030",
    "windows-31j": "cp932",
    "shift_jis": "cp932",
}


def _text(raw: bytes, encoding: str = "") -> str:
    preferred = _ENCODINGS.get(encoding.lower())
    for codec in (preferred,) if preferred else ("utf-8-sig", "cp936", "cp932", "gb18030"):
        try:
            return raw.decode(codec)
        except UnicodeDecodeError:
            continue
    return raw.decode("utf-8", errors="backslashreplace")


class _Reader:
    def __init__(self, data: bytes, raw_strings: bool):
        self.stream = io.BytesIO(data)
        self.raw_strings = raw_strings
        self.symbols: list[str] = []
        self.objects: list[tuple[Any, int, int] | None] = []
        self.expanded = 0
        self.deepest = 0

    def _charge(self, size: int) -> None:
        self.expanded += size
        if self.expanded > _MAX_EXPANDED:
            raise ValueError("Marshal data expands beyond the size limit")

    def _take(self, length: int) -> bytes:
        chunk = self.stream.read(length)
        if len(chunk) != length:
            raise ValueError("Truncated Marshal record")
        return chunk

    def _long(self) -> int:
        prefix = int.from_bytes(self._take(1), "little", signed=True)
        if prefix == 0:
            return 0
        if abs(prefix) > 4:
            return prefix - 5 if prefix > 0 else prefix + 5
        size = abs(prefix)
        value = int.from_bytes(self._take(size), "little")
        return value if prefix > 0 else value - (1 << (8 * size))

    def _length(self) -> int:
        size = self._long()
        if not 0 <= size <= _MAX_FILE:
            raise ValueError(f"Invalid Marshal length {size}")
        return size

    def _bytes(self) -> bytes:
        size = self._length()
        self._charge(size)
        return self._take(size)

    def _fields(self, depth: int) -> dict:
        fields = {}
        for _ in range(self._length()):
            key = self._read(depth)
            if not isinstance(key, str):
                raise ValueError("Expected a symbol for a field name")
            fields[key.removeprefix("@")] = self._read(depth)
        return fields

    def _binary(self, name: str, raw: bytes) -> dict:
        if name == "Table":
            if len(raw) < 20:
                raise ValueError("Truncated RGSS Table")
            dim, x, y, z, count = struct.unpack_from("<5I", raw)
            if not 1 <= dim <= 3 or count != x * y * z or len(raw) != 20 + count * 2:
                raise ValueError("Invalid RGSS Table dimensions")
            self._charge(count * 32)
            data = [v for (v,) in struct.iter_unpack("<h", memoryview(raw)[20:])]
            return {"xsize": x, "ysize": y, "zsize": z, "data": data}
        if name in ("Color", "Tone"):
            if len(raw) != 32:
                raise ValueError(f"Invalid RGSS {name}")
            channels = struct.unpack("<4d", raw)
            if not all(map(math.isfinite, channels)):
                raise ValueError(f"Non-finite channel in RGSS {name}")
            keys = ("red", "green", "blue", "gray" if name == "Tone" else "alpha")
            return {"__class__": name, **dict(zip(keys, channels, strict=True))}
        return {"__class__": name, "base64": base64.b64encode(raw).decode("ascii")}

    def _object(self, tag: bytes, depth: int) -> Any:
        if tag == b"[":
            return [self._read(depth) for _ in range(self._length())]
        if tag in (b"{", b"}"):
            result = {}
            for _ in range(self._length()):
                key = self._read(depth)
                if not isinstance(key, (int, str)):
                    raise ValueError("Expected a numeric or text hash key")
                result[key] = self._read(depth)
            if tag == b"}":
                self._read(depth)  # Hash default is not a stored entry.
            return result
        if tag == b'"':
            return self._bytes()
        if tag == b"l":
            sign, words = self._take(1), self._length()
            if sign not in (b"+", b"-") or words > 256:
                raise ValueError("Invalid Marshal bignum")
            value = int.from_bytes(self._take(words * 2), "little")
            return value if sign == b"+" else -value
        if tag == b"f":
            value = float(self._bytes().partition(b"\0")[0])
            if not math.isfinite(value):
                raise ValueError("Non-finite Marshal float")
            return value
        if tag in (b"o", b"S", b"u", b"U", b"d"):
            name = self._read(depth)
            if not isinstance(name, str):
                raise ValueError("Invalid Marshal class name")
            if tag == b"u":
                return self._binary(name, self._bytes())
            if tag in (b"o", b"S"):
                return {**self._fields(depth), "__class__": name}
            return {"__class__": name, "state": self._read(depth)}
        if tag in (b"c", b"m", b"M"):
            return _text(self._bytes())
        if tag == b"/":
            return {"pattern": _text(self._bytes()), "options": self._take(1)[0]}
        raise ValueError(f"Unsupported Marshal tag {tag!r} at offset {self.stream.tell() - 1}")

    def _read(self, depth: int = 0) -> Any:
        if depth > _MAX_DEPTH:
            raise ValueError("Excessive Marshal nesting")
        start = self.expanded
        self._charge(64)
        tag = self._take(1)
        ivars = tag == b"I"
        if ivars:
            tag = self._take(1)
        if tag in (b"0", b"T", b"F"):
            return None if tag == b"0" else tag == b"T"
        if tag == b"i":
            return self._long()
        if tag == b":":
            symbol = _text(self._bytes())
            self.symbols.append(symbol)
            if ivars:
                self._fields(depth + 1)
            return symbol
        if tag == b";":
            index = self._length()
            if index >= len(self.symbols):
                raise ValueError("Invalid Marshal symbol link")
            symbol = self.symbols[index]
            self._charge(len(symbol))
            return symbol
        if tag == b"@":
            index = self._length()
            entry = self.objects[index] if index < len(self.objects) else None
            if entry is None:
                raise ValueError("Invalid or circular Marshal object link")
            value, cost, height = entry
            if depth + height > _MAX_DEPTH:
                raise ValueError("Excessive nesting through Marshal object links")
            self.deepest = max(self.deepest, depth + height)
            self._charge(cost)
            return value
        if tag in (b"C", b"e"):
            self._read(depth + 1)
            value = self._read(depth + 1)
            if ivars:
                self._fields(depth + 1)
            return value

        # Reserve the index before reading children. JSON cannot represent cycles.
        index = len(self.objects)
        self.objects.append(None)
        previous, self.deepest = self.deepest, depth
        value = self._object(tag, depth + 1)
        attrs = self._fields(depth + 1) if ivars else {}
        if isinstance(value, bytes) and not self.raw_strings:
            encoding = attrs.get("encoding", "")
            value = _text(value, encoding if isinstance(encoding, str) else "")
        self.objects[index] = (value, self.expanded - start, self.deepest - depth)
        self.deepest = max(previous, self.deepest)
        return value

    def read(self) -> Any:
        if self._take(2) != b"\x04\x08":
            raise ValueError("Expected Ruby Marshal 4.8")
        value = self._read()
        if self.stream.read(1):
            raise ValueError("Trailing data after Marshal root")
        return value


def _load(path: Path, raw_strings: bool) -> Any:
    with path.open("rb") as stream:
        length = os.fstat(stream.fileno()).st_size
        if length > _MAX_FILE:
            raise ValueError(f"{path.name} exceeds the Marshal size limit")
        data = stream.read(length + 1)
        if len(data) != length:
            raise ValueError(f"{path.name} changed during extraction")
    return _Reader(data, raw_strings).read()


def load(path: Path) -> Any:
    return _load(path, raw_strings=False)


def load_scripts(path: Path) -> list[dict]:
    entries = _load(path, raw_strings=True)
    if not isinstance(entries, list):
        raise ValueError("Expected a list of RGSS scripts")
    scripts = []
    remaining = _MAX_SCRIPTS
    for index, row in enumerate(entries):
        # Some editors append cached source strings. The compressed slot is authoritative.
        if not isinstance(row, list) or len(row) not in (3, 4, 5) or not all(
            isinstance(field, bytes) for field in row[3:]
        ):
            raise ValueError(f"Invalid script entry {index}")
        ident, name, compressed = row[:3]
        if type(ident) is not int or not isinstance(name, bytes) or not isinstance(compressed, bytes):
            raise ValueError(f"Invalid script fields at entry {index}")
        inflater = zlib.decompressobj()
        try:
            source = inflater.decompress(compressed, remaining + 1)
        except zlib.error as exc:
            raise ValueError(f"Invalid script compression at entry {index}") from exc
        if len(source) > remaining or not inflater.eof or inflater.unused_data:
            raise ValueError(f"Oversized or malformed script at entry {index}")
        remaining -= len(source)
        scripts.append({"id": ident, "name": _text(name), "source": _text(source)})
    return scripts
