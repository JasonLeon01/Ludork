from __future__ import annotations

import struct


def _little_endian(codes: str) -> struct.Struct:
    return struct.Struct("<" + codes)


def layout(fields: tuple[tuple[str, str], ...]) -> struct.Struct:
    return _little_endian("".join(code for _, code in fields))


UINT32 = _little_endian("I")
UINT64 = _little_endian("Q")
UINT32_MAX = (1 << (8 * UINT32.size)) - 1
UINT64_MAX = (1 << (8 * UINT64.size)) - 1

MATERIAL_ANALYSIS_VERSION = 1

LDPK_MAGIC = b"LDPK"
LDPK_VERSION = 1
LDPK_FLAGS = 0
LDPK_DIRECTORY_FLAG = 1
LDPK_ALIGNMENT = 8
LDPK_BLOCK_SIZE = 1024 * 1024
LDPK_BLOCK_ZLIB_FLAG = 1
LDPK_COMPRESSION_LEVEL = 6
LDPK_HEADER_FIELDS = (
    ("Magic", "4s"), ("Version", "H"), ("Flags", "H"),
    ("GroupLength", "I"), ("EntryCount", "I"), ("IndexOffset", "Q"),
    ("IndexSize", "Q"), ("IndexCrc", "I"), ("Reserved", "I"),
)
LDPK_ENTRY_FIELDS = (
    ("PathLength", "I"), ("Flags", "I"), ("DataOffset", "Q"),
    ("DataSize", "Q"), ("StoredSize", "Q"), ("DataCrc", "I"), ("BlockCount", "I"),
)
LDPK_BLOCK_FIELDS = (
    ("StoredSize", "I"), ("Flags", "I"), ("DataCrc", "I"),
)
LDPK_HEADER = layout(LDPK_HEADER_FIELDS)
LDPK_ENTRY = layout(LDPK_ENTRY_FIELDS)
LDPK_BLOCK = layout(LDPK_BLOCK_FIELDS)

SHADER_MAGIC = b"LDSC"
DATA_MAGIC = b"LDDC"
ENCRYPTED_VERSION = 1
ENCRYPTED_ZLIB_FLAG = 1
ENCRYPTED_HEADER_FIELDS = (
    ("Magic", "4s"), ("Version", "B"), ("Flags", "B"),
    ("Reserved", "H"), ("SourceSize", "I"), ("Checksum", "I"), ("Nonce", "Q"),
)
ENCRYPTED_HEADER = layout(ENCRYPTED_HEADER_FIELDS)
KEY_SEED = 0xD6E8FEB86659FD93
STREAM_MULTIPLIER = 0x2545F4914F6CDD1D
STREAM_FALLBACK = 0x9E3779B97F4A7C15
STREAM_RIGHT_SHIFT_FIRST = 12
STREAM_LEFT_SHIFT = 25
STREAM_RIGHT_SHIFT_LAST = 27
STREAM_BLOCK_SIZE = UINT64.size
MAX_SHADER_SIZE = 64 * 1024 * 1024
MAX_DATA_SIZE = 512 * 1024 * 1024

DATA_MAXIMUM_DEPTH = 256
DATA_INTEGER = _little_endian("Bq")
DATA_FLOAT = _little_endian("Bd")
DATA_NULL_TAG = 0
DATA_FALSE_TAG = 1
DATA_TRUE_TAG = 2
DATA_INTEGER_TAG = 3
DATA_FLOAT_TAG = 4
DATA_STRING_TAG = 5
DATA_ARRAY_TAG = 6
DATA_MAP_TAG = 7

NET_VERSION = 1
NET_LIMITS = {
    "MaxFrameBytes": 2 * 1024 * 1024,
    "MaxDepth": 64,
    "MaxNodes": 65536,
    "MaxNameBytes": 128,
    "MaxErrorCodeBytes": 64,
    "MaxErrorMessageBytes": 16 * 1024,
}
NET_ENUMS = {
    "Opcode": (
        ("Snapshot", "snapshot", 1),
        ("Call", "rpc", 2),
        ("Send", "send", 3),
        ("SnapshotSuccess", "snapshotSuccess", 4),
        ("CallSuccess", "rpcSuccess", 5),
        ("Error", "error", 6),
        ("Event", "event", 7),
    ),
    "Tag": (
        ("Nil", "nil", 0),
        ("FalseValue", "no", 1),
        ("TrueValue", "yes", 2),
        ("Integer", "int", 3),
        ("Float", "float", 4),
        ("String", "bytes", 5),
        ("Table", "table", 6),
    ),
}
