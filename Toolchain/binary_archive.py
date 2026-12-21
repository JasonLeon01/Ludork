from __future__ import annotations

import struct
import zlib

from .runtime_formats import UINT32, UINT32_MAX


class MemoryReader:
    def __init__(self, data: bytes, error_type: type[RuntimeError]) -> None:
        self._data = memoryview(data)
        self._position = 0
        self._error_type = error_type

    @property
    def remaining(self) -> memoryview:
        return self._data[self._position:]

    def take(self, size: int, message: str) -> memoryview:
        if size < 0 or size > len(self._data) - self._position:
            raise self._error_type(message)
        start = self._position
        self._position += size
        return self._data[start:self._position]

    def read(self, layout: struct.Struct, message: str) -> tuple:
        return layout.unpack(self.take(layout.size, message))


class MemoryWriter:
    def __init__(self, limit: int | None = None) -> None:
        self.buffer = bytearray()
        self._limit = limit

    def _require(self, count: int) -> None:
        if self._limit is not None and count > self._limit - len(self.buffer):
            raise ValueError("Binary data exceeds the maximum payload size")

    def write_bytes(self, data: bytes) -> None:
        self._require(len(data))
        self.buffer.extend(data)

    def write_byte(self, value: int) -> None:
        self._require(1)
        self.buffer.append(value)

    def write(self, layout: struct.Struct, *values: int | float | bytes) -> None:
        self._require(layout.size)
        self.buffer.extend(layout.pack(*values))

    @staticmethod
    def _count_bytes(count: int) -> bytes:
        if not 0 <= count <= UINT32_MAX:
            raise ValueError("Binary data length exceeds uint32")
        return UINT32.pack(count)

    def write_count(self, count: int) -> None:
        self.write_bytes(self._count_bytes(count))

    def write_string(self, value: str | bytes) -> None:
        data = value.encode("utf-8") if isinstance(value, str) else value
        prefix = self._count_bytes(len(data))
        self._require(len(prefix) + len(data))
        self.buffer.extend(prefix)
        self.buffer.extend(data)


class DecompressedSizeError(ValueError):
    pass


def decompress_zlib(data: bytes, expected_size: int) -> bytes:
    if expected_size < 0:
        raise DecompressedSizeError("Negative decompressed size")
    inflater = zlib.decompressobj()
    result = inflater.decompress(data, expected_size + 1)
    if len(result) <= expected_size and (
        not inflater.eof or inflater.unused_data or inflater.unconsumed_tail
    ):
        raise ValueError("Incomplete or trailing zlib data")
    if len(result) != expected_size:
        raise DecompressedSizeError("Decompressed size does not match the declared length")
    return result
