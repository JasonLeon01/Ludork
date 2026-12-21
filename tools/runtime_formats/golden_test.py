"""Check fixed v1 vectors and, with the native test executable, both directions."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import zlib

from Toolchain.binary_archive import decompress_zlib
from Toolchain.binary_data import encode_data
from Toolchain.finalize_package import (
    ShaderCodecError,
    _apply_stream,
    decode_shader_bytes,
    encode_shader_bytes,
    encrypt_data,
)
from Toolchain.ldpak import LdPakError, validate_ldpak, write_ldpak
from Toolchain.versions import read_versions


# These bytes are the contract, independent of the production layout constants.
# UTF-8 keys sort "a" before "雪". The array covers tags 0–4 and both empty
# container types. The last value contains five bytes, including an embedded NUL.
DATA_PATH = Path("Maps/雪.json")
DATA = {"雪": "A\0猫", "a": [None, False, True, -(2**63), 2**63 - 1, -1.25, [], {}]}
PAYLOAD = bytes.fromhex("""
    07 02000000
      01000000 61 06 08000000
        00 01 02 03 0000000000000080 03 ffffffffffffff7f
        04 000000000000f4bf 06 00000000 07 00000000
      03000000 e99baa 05 05000000 4100e78cab
""")
SHADER = "// 雪\nvoid main() {}\n".encode()

# Each first line is magic, version, flags, reserved, length, CRC32 and nonce.
# Packaged files use the first eight SHA-256 bytes in digest order (zlib 1.2.13).
LDC = bytes.fromhex("""
    4c444443 01 01 0000 48000000 0c51659c a054b6b04fb53fc8
    c6cfae7527173a5c7650f0a69415fae160bf70e7b827a495fe155e89582d0980
    915b0b9770fb8d33390d956fd79906571d9b71a0c17b4072
""")
LDSC = bytes.fromhex("""
    4c445343 01 01 0000 16000000 23eced39 8895c1290c2a3d30
    ca68041e5fb54eec02de78e481bab1c705e7325b30596e5d3664dd8f3513
""")
# Historical native writers used FNV-1a for Data/Maps/雪.ldc and the reversed
# SHA-256 prefix for /Game/Assets/Shaders/Effects/Cloud.frag.hlsl.
OLD_DATA = bytes.fromhex("""
    4c444443 01 01 0000 48000000 0c51659c d3f79ce74124f2e6
    95f9a03e7d33bb94a4d53fe61e969dd7a92c4f02bff7b4f995cb1bfaf7cac98b
    7f9daeda175f1ad6097f245e22d7c38c3df992a9c6033850
""")
OLD_SHADER = bytes.fromhex("""
    4c445343 01 01 0000 16000000 23eced39 de77d3ecd9030515
    63affd740b93a66e4110fd390104421530d9a81bae3df7eaa4ae7f57a295
""")

# Assets/x.bin starts at 48. The index at 56 has one entry and one raw block.
PACKAGE = bytes.fromhex("""
    4c44504b 0100 0000 06000000 01000000 3800000000000000 3900000000000000 e0d19677 00000000
    417373657473 0000 0001feff 00000000
    05000000 00000000 3000000000000000 0400000000000000 0400000000000000 9596bb87 01000000
    782e62696e 04000000 00000000 9596bb87
""")


def equal(label: str, actual: bytes, expected: bytes) -> None:
    if actual != expected:
        raise AssertionError(f"{label}: expected {expected.hex()}, got {actual.hex()}")


def stream(encoded: bytes) -> bytes:
    return _apply_stream(encoded[24:], int.from_bytes(encoded[16:24], "little"))


def check_envelope(label: str, encoded: bytes, golden: bytes, source: bytes,
                   compressed: bytes, version: str) -> None:
    # A different DEFLATE representation may change only the body. Compare the
    # compressor output separately so a codec regression cannot look like zlib drift.
    if version == "1.2.13" or compressed == stream(golden):
        equal(label, encoded, golden)
    equal(label + " header", encoded[:24], golden[:24])
    equal(label + " compressed bytes", stream(encoded), compressed)
    equal(label + " source", decompress_zlib(stream(encoded), len(source)), source)


def corruptions(data: bytes, fields: dict[str, int]):
    for name, offset in fields.items():
        yield name, data[:offset] + bytes([data[offset] ^ 1]) + data[offset + 1:]
    yield "truncated", data[:-1]
    yield "trailing", data + b"\0"


def check_packages(root: Path) -> None:
    assets = root / "Assets"
    assets.mkdir()
    (assets / "x.bin").write_bytes(b"\x00\x01\xfe\xff")
    for name in ("single", "packed"):
        package = root / name / "Assets.ldpak"
        package.parent.mkdir()
        write_ldpak(assets, package)
        validate_ldpak(package)
        if name == "single":
            equal("LDPK", package.read_bytes(), PACKAGE)
            (assets / "blocks.bin").write_bytes(b"A" * (1024 * 1024) + b"\xff")
            (assets / "empty.bin").touch()

    fields = {"magic": 0, "version": 4, "index-size": 24, "index-crc": 32, "block-crc": 48}
    for name, data in [("short-header", PACKAGE[:39]), *corruptions(PACKAGE, fields)]:
        package = root / "bad-pack" / name / "Assets.ldpak"
        package.parent.mkdir(parents=True)
        package.write_bytes(data)
        try:
            validate_ldpak(package)
        except LdPakError:
            continue
        raise AssertionError(f"Accepted invalid LDPK: {name}")


def check_payloads(root: Path) -> None:
    equal("binary tree", encode_data(DATA), PAYLOAD)
    source = json.dumps(DATA, ensure_ascii=False).encode()
    (root / "source.json").write_bytes(source)
    data = root / "python" / DATA_PATH
    data.parent.mkdir(parents=True)
    data.write_bytes(source)
    encrypt_data(root / "python")
    ldc = data.with_suffix(".ldc").read_bytes()
    shader_path = Path("Effects/Cloud.frag")
    shader = encode_shader_bytes(shader_path, SHADER)
    empty = encode_shader_bytes(shader_path, b"")
    equal("empty shader", decode_shader_bytes(empty), b"")
    for label, encoded, golden, plain in (("LDC", ldc, LDC, PAYLOAD), ("shader", shader, LDSC, SHADER)):
        check_envelope(label, encoded, golden, plain, zlib.compress(plain, 9), zlib.ZLIB_RUNTIME_VERSION)
    for packet in (LDC, OLD_DATA):
        equal("stored data", decompress_zlib(stream(packet), len(PAYLOAD)), PAYLOAD)
    for packet in (LDSC, OLD_SHADER, shader):
        equal("stored shader", decode_shader_bytes(packet), SHADER)
    for name, content in {
        "payload.bin": PAYLOAD, "golden.ldc": LDC, "fnv.ldc": OLD_DATA, "python.ldc": ldc,
        "source.frag": SHADER, "golden.ldsc": LDSC, "big-endian.ldsc": OLD_SHADER, "python.ldsc": shader,
        "empty.ldsc": empty,
    }.items():
        (root / name).write_bytes(content)

    fields = {"magic": 0, "version": 4, "flags": 5, "reserved": 7, "size": 8, "crc": 12}
    for directory, packet in (("bad-shader", LDSC), ("bad-data", LDC)):
        (root / directory).mkdir()
        cases = [("short-header", packet[:23]), *corruptions(packet, fields)]
        if directory == "bad-shader":
            one = encode_shader_bytes(shader_path, b"x")
            cases.append(("false-empty", one[:8] + bytes(8) + one[16:]))
        for name, damaged in cases:
            (root / directory / name).write_bytes(damaged)
            if directory == "bad-shader":
                try:
                    decode_shader_bytes(damaged)
                except ShaderCodecError:
                    continue
                raise AssertionError(f"Accepted invalid shader: {name}")
    (root / "bad-tree").mkdir()
    invalid = {
        "tag": b"\xff",
        "string-length": bytes.fromhex("05 ffffffff"),
        "duplicate-key": bytes.fromhex("07 02000000 00000000 01 00000000 02"),
        "infinity": bytes.fromhex("04 000000000000f07f"),
    }
    invalid.update(corruptions(PAYLOAD, {"count": 1}))
    for name, damaged in invalid.items():
        (root / "bad-tree" / name).write_bytes(damaged)


def check_native(root: Path, executable: Path) -> None:
    data = root / "Data" / DATA_PATH.with_suffix(".ldc")
    data.parent.mkdir(parents=True)
    subprocess.run([executable.resolve()], cwd=root, check=True)
    native_zlib = read_versions(Path(__file__).resolve().parents[2] / "versions.conf")["ZLIB_VERSION"]
    for name, file, golden, plain in (("data", data, LDC, PAYLOAD), ("shader", root / "native.ldsc", LDSC, SHADER)):
        compressed = (root / (name + ".zlib")).read_bytes()
        check_envelope("C++ " + name, file.read_bytes(), golden, plain, compressed, native_zlib)
        if native_zlib == zlib.ZLIB_RUNTIME_VERSION or compressed == zlib.compress(plain, 9):
            python_file = "python.ldc" if name == "data" else "python.ldsc"
            equal("C++ vs Python " + name, file.read_bytes(), (root / python_file).read_bytes())
    equal("C++ shader", decode_shader_bytes((root / "native.ldsc").read_bytes()), SHADER)
    print(f"Native zlib {native_zlib}, Python zlib {zlib.ZLIB_RUNTIME_VERSION}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", nargs="?", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        check_payloads(root)
        check_packages(root)
        if args.executable is not None:
            check_native(root, args.executable)
    print("Runtime format golden tests passed")
