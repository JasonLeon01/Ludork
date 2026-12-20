from __future__ import annotations

from collections import deque
from collections.abc import Iterator
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
import json
from pathlib import Path, PurePosixPath

from .file_workers import process_worker_count
from .lua_syntax.lexer import tokenize
from .lua_syntax.lua_token import LuaToken
from .pack_error import PackError
from .packaging_constants import EXIT_PROJECT

H5MOTA_PLACEHOLDER = "/*LUDORK_WEB_H5MOTA*/null"


def _region_maps(path: Path) -> set[PurePosixPath]:
    # Read the two literal table levels without executing project Lua at pack time.
    tokens = deque(tokenize(path.read_text(encoding="utf-8-sig")))

    def take(value: str) -> bool:
        if tokens and tokens[0].lexeme == value:
            tokens.popleft()
            return True
        return False

    def expect(value: str) -> None:
        if not take(value):
            raise ValueError(f"expected {value!r}")

    def require(kind: str) -> LuaToken:
        if not tokens or tokens[0].kind != kind:
            raise ValueError(f"expected a literal {kind}")
        return tokens.popleft()

    def fields() -> Iterator[None]:
        expect("{")
        while not take("}"):
            yield
            if not (take(",") or take(";")):
                expect("}")
                return

    def string() -> str:
        value = require("string").string_value
        if not value:
            raise ValueError("empty string")
        return value.decode("utf-8")

    variable = None
    if take("local"):
        variable = require("name").lexeme
        expect("=")
    else:
        expect("return")
    regions: set[str] = set()
    maps: set[PurePosixPath] = set()
    for _ in fields():
        if take("["):
            region = string()
            expect("]")
        else:
            region = require("name").lexeme
        if region in regions:
            raise ValueError(f"duplicate region {region!r}")
        regions.add(region)
        expect("=")
        for _ in fields():
            name = string().replace("\\", "/").split("Data/Maps/", 1)[-1]
            floor = PurePosixPath(name)
            if not floor.name or floor.is_absolute() or ".." in floor.parts or "\0" in name:
                raise ValueError(f"invalid map path {name!r}")
            if floor.suffix.lower() == ".json":
                floor = floor.with_suffix("")
            maps.add(floor)
    take(";")
    if variable:
        expect("return")
        expect(variable)
        take(";")
    if tokens:
        raise ValueError(f"unexpected token {tokens[0].lexeme!r} at line {tokens[0].line}")
    return maps


def _floor_count(project: Path) -> int:
    path = project / "Scripts/Source/Configs/RegionDict.lua"
    if not path.exists():
        return 0
    try:
        maps = _region_maps(path)
    except ValueError as error:
        raise PackError(f"{path}: h5mota requires a static region table of map path lists: {error}", EXIT_PROJECT) from error
    root = project / "Data/Maps"
    worlds = {PurePosixPath(manifest.parent.relative_to(root).as_posix()) for manifest in root.rglob("_world.json")}
    return len({floor.parent / "_world" if floor.parent in worlds else floor for floor in maps})


def _difficulties(path: Path) -> list[dict[str, str | int]]:
    if not path.exists():
        return []
    try:
        data = json.loads(path.read_text(encoding="utf-8-sig"))
    except ValueError as error:
        raise PackError(f"{path}: {error}", EXIT_PROJECT) from error
    if not isinstance(data, dict) or set(data) != {"difficulties"} or not isinstance(data["difficulties"], list):
        raise PackError(f"{path} must contain a difficulties array.", EXIT_PROJECT)
    names: set[str] = set()
    for index, item in enumerate(data["difficulties"]):
        if (not isinstance(item, dict) or set(item) != {"name", "hard", "title"}
                or any(not isinstance(item[k], str) or not item[k].strip() or "\0" in item[k] for k in ("name", "title"))
                or type(item["hard"]) is not int or abs(item["hard"]) > 2**53 - 1):
            raise PackError(f"{path}: difficulties[{index}] needs a name, title and safe integer hard.", EXIT_PROJECT)
        if item["name"] in names:
            raise PackError(f"{path}: duplicate difficulty {item['name']!r}.", EXIT_PROJECT)
        for field in ("name", "title"):
            try:
                item[field].encode("utf-8")
            except UnicodeEncodeError as error:
                raise PackError(f"{path}: difficulties[{index}].{field} must be valid UTF-8.", EXIT_PROJECT) from error
        names.add(item["name"])
    return data["difficulties"]


@dataclass(frozen=True)
class H5MotaPackage:
    name: str
    entry: bytes
    floors: int
    difficulties: list[dict[str, str | int]]

    def stage(self, staging: Path, index: str) -> str:
        if index.count(H5MOTA_PLACEHOLDER) != 1:
            raise PackError("Web build is missing the h5mota configuration placeholder.", EXIT_PROJECT)
        files = {staging / "main.js": self.entry}
        if self.floors:
            floors = "".join(f'main.floors.MT{i}={{"floorId":"MT{i}"}};\n' for i in range(1, self.floors + 1))
            files[staging / "project/floors.min.js"] = floors.encode("ascii")
        if self.difficulties:
            data = json.dumps({"main": {"levelChoose": self.difficulties}}, ensure_ascii=False, separators=(",", ":"))
            declaration = "var data_a1e2fb4a_e986_4524_b0da_9b7ba7c0874d = \n"
            files[staging / "project/data.js"] = (declaration + data + "\n").encode("utf-8")
        if self.floors or self.difficulties:
            (staging / "project").mkdir()
        with ThreadPoolExecutor(max_workers=min(len(files), process_worker_count())) as workers:
            list(workers.map(Path.write_bytes, files, files.values()))
        config = json.dumps({"name": self.name, "difficulties": self.difficulties}, separators=(",", ":"))
        return index.replace(H5MOTA_PLACEHOLDER, config.replace("<", "\\u003c"))


def read_h5mota_package(project: Path, app_name: str) -> H5MotaPackage:
    with ThreadPoolExecutor(max_workers=min(3, process_worker_count())) as workers:
        entry = workers.submit((project / "Engine/PlatformHosts/Web/main.js").read_bytes)
        floors = workers.submit(_floor_count, project)
        difficulties = workers.submit(_difficulties, project / "Data/Configs/H5Mota.json")
        return H5MotaPackage(app_name, entry.result(), floors.result(), difficulties.result())
