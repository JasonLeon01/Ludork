"""Read unpacked mota-js projects as data. Never run the project's JavaScript."""

import json
import re
from collections import defaultdict

import pyjson5

from .floors import Floor, build_floor
from .terrain import Board, crop

CELL_FIELDS = (
    "changeFloor",
    "beforeBattle",
    "afterBattle",
    "afterGetItem",
    "afterOpenDoor",
    "autoEvent",
    "cannotMove",
    "cannotMoveIn",
)


def _wall(num, tiles):
    if num == 17:
        return True  # Built-in air wall.
    tile = tiles.get(str(num))
    if not tile:
        return False
    if tile.get("cls") not in ("terrains", "animates", "autotile", "tileset"):
        return False
    if tile.get("event") or tile.get("script") or tile.get("trigger") not in (None, "null"):
        return False
    if re.search(r"door|portal|^(up|down)Floor$", tile.get("id", ""), re.I):
        return False
    blocked = tile.get("noPass")
    if blocked is not None:
        return blocked in (True, "true")
    return tile.get("canPass") in (None, False, "false")


def terrain(num, tiles):
    if num == 0:
        return "ground"
    if num == 17:
        return "void"
    if _wall(num, tiles):
        return "wall"
    tile = tiles.get(str(num), {})
    if tile.get("canPass") in (True, "true") or tile.get("noPass") in (False, "false"):
        return "ground"
    return "unknown"


def _board(raw, tiles, landings):
    grid = raw["map"]
    n = len(grid)
    # Removing complete rings preserves the aspect ratio and parity.
    if (
        n < 11
        or n % 2 == 0
        or any(raw.get(k, n) != n for k in ("width", "height"))
        or any(len(row) != n for row in grid)
    ):
        return None
    occupied = {
        coord
        for field in ("events", *CELL_FIELDS)
        for coord, value in (raw.get(field) or {}).items()
        if value and (field != "autoEvent" or any(value.values()))
    }
    occupied.update(landings)
    for key in ("upFloor", "downFloor", "flyPoint"):
        loc = raw.get(key)
        if isinstance(loc, list) and len(loc) == 2:
            occupied.add(f"{loc[0]},{loc[1]}")
    board = Board(0, 0, n)
    while board.size >= 11 and all(
        f"{x},{y}" not in occupied and _wall(grid[y][x], tiles) for x, y in board.ring(0)
    ):
        board = Board(board.x + 1, board.y + 1, board.size - 2)
    return board if board.size in (11, 13) else None


def _object(source):
    # Both "var maps_<uuid> = {...}" and "main.floors.MT0 = {...}".
    payload = source.partition("=")[2].strip().removesuffix(";")
    try:
        value = json.loads(payload)
    except json.JSONDecodeError:
        try:
            value = pyjson5.decode(payload)
        except pyjson5.Json5DecoderException as exc:
            raise ValueError(exc.message) from exc
    if not isinstance(value, dict):
        raise ValueError("Expected an H5 object")
    return value


# Older towers sometimes express an enemy's lifesteal ratio as an integer fraction.
# Preserve strings and comments verbatim. No general JavaScript evaluation.
_ENEMY_TOKENS = re.compile(
    r'''"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|//[^\n]*|/\*.*?\*/'''
    r'|:\s*(\d{1,12})\s*/\s*([1-9]\d{0,11})(?=\s*[,}])',
    re.S,
)


def _enemies(source):
    def ratio(match):
        if not match[1]:
            return match[0]
        return ": " + str(int(match[1]) / int(match[2]))

    return _object(_ENEMY_TOKENS.sub(ratio, source))


def read_source(path):
    return path.read_text(encoding="utf-8-sig")


def read_object(path):
    return _object(read_source(path))


def packed_objects(path, pattern):
    # Only split literal assignments. Object values still go through the static reader.
    source = read_source(path)
    matches = list(re.finditer(pattern, source))
    if not matches:
        raise ValueError(f"No object assignments in {path}")
    for i, match in enumerate(matches):
        end = matches[i + 1].start() if i + 1 < len(matches) else len(source)
        yield match[1], source[match.start():end].rstrip(" ;,\r\n")


def packed_assets(path):
    return dict(packed_objects(path, r"(?:var\s+|,|;)([a-z]+)_[0-9a-f_]{36}\s*="))


def floor_data(ident, source):
    if "sample" in ident.casefold():
        return None
    floor = _object(source)
    if any("sample" in str(floor.get(key, "")).casefold() for key in ("floorId", "title", "name")):
        return None
    return floor


def read_floor(path):
    return floor_data(path.stem, read_source(path))


def _actions(value, common, stack=()):
    """Walk actions attached to one cell, including named common events."""
    if isinstance(value, list):
        for entry in value:
            yield from _actions(entry, common, stack)
    elif isinstance(value, dict):
        yield value
        if value.get("type") == "insert":
            name = value.get("name")
            if name in common and name not in stack and len(stack) < 16:
                yield from _actions(common[name], common, stack + (name,))
        for key in ("data", "true", "false", "yes", "no", "choices", "caseList", "action"):
            if key in value:
                yield from _actions(value[key], common, stack)


def _static_tables(start):
    tables = {}
    for action in _actions(start, {}):
        source = action.get("function", "")
        for match in re.finditer(r"\bflags\.(\w+)\s*=\s*(\{[^{}]*\})", source):
            try:
                table = json.loads(match[2])
            except ValueError:
                continue
            if all(isinstance(v, str) for v in table.values()):
                tables[match[1]] = table
    return tables


def _inserted_transfer(source, tables, ident):
    # Only resolve literal actions with a static per-floor lookup.
    def resolve(match):
        target = tables.get(match[1], {}).get(ident)
        return json.dumps(target)

    for match in re.finditer(r"\bcore\.insertAction\(\s*(\{[^{}]*\})\s*\)", source):
        text = re.sub(r"\bflags\.(\w+)\[core\.status\.floorId\]", resolve, match[1])
        try:
            action = json.loads(text)
        except ValueError:
            continue
        if action.get("type") == "changeFloor" and action.get("floorId"):
            yield action


def _position(floor, x, y, change, dest, tiles):
    stair = change.get("stair")
    if isinstance(stair, list):
        return tuple(stair) if len(stair) == 2 else (None, None)
    if stair == ":now":
        return x, y
    if stair in (":symmetry_x", ":symmetry_y", ":symmetry"):
        return (
            x if stair == ":symmetry_y" else len(floor["map"][0]) - 1 - x,
            y if stair == ":symmetry_x" else len(floor["map"]) - 1 - y,
        )
    if stair and dest:
        if isinstance(dest.get(stair), list):
            return dest[stair]
        for j, row in enumerate(dest["map"]):
            for i, num in enumerate(row):
                if tiles.get(str(num), {}).get("id") == stair:
                    event = dest.get("events", {}).get(f"{i},{j}")
                    if not isinstance(event, dict) or event.get("enable") is not False:
                        return i, j
        return None, None
    return change.get("loc") or (x, y)


class H5Project:
    ASSETS = ("maps", "data", "enemys", "events", "functions", "plugins", "items")

    def __init__(self, assets):
        self.tiles = _object(assets["maps"])
        self.common = _object(assets["events"]).get("commonEvent", {}) if "events" in assets else {}
        self.enemies = {
            ident: {
                "id": ident,
                "name": row.get("name", ""),
                "atk": row.get("atk"),
                "pdef": row.get("def"),
                "maxhp": row.get("hp"),
            }
            for ident, row in _enemies(assets["enemys"]).items()
        }
        data = _object(assets["data"])
        self.order = data["main"]["floorIds"]
        first = data.get("firstData", {})
        self.tables = _static_tables(first.get("startText", []))
        self.start_floor = first.get("floorId")
        self.start = (first.get("hero") or {}).get("loc") or {}
        self.scripts = [
            {"id": key, "name": key + ".js", "source": value}
            for key, value in assets.items()
            if key not in ("events", "enemys")
        ]
        self.floors = {}
        self.boards = {}

    def register(self, path, raw):
        ident = raw["floorId"]
        if ident in self.floors:
            if self.floors[ident][0].stem == ident:
                return
            if path.stem != ident:
                raise ValueError(f"Duplicate floor ID {ident}")
        self.floors[ident] = (path, raw)
        self.boards.clear()

    def _destination(self, ident, change):
        dst = change.get("floorId") or ":now"
        if dst in (":before", ":next") and ident in self.order:
            index = self.order.index(ident) + (1 if dst == ":next" else -1)
            dst = self.order[index] if 0 <= index < len(self.order) else ident
        elif dst == ":now":
            dst = ident
        return dst

    def _locate_boards(self):
        # A one-way arrival can use a visually solid border with no return event.
        landings = defaultdict(set)
        if self.start_floor and isinstance(self.start, dict):
            landings[self.start_floor].add(f"{self.start.get('x')},{self.start.get('y')}")
        for _, raw in self.floors.values():
            exits = set(raw.get("changeFloor") or {}) | set(raw.get("events") or {})
            for y, row in enumerate(raw["map"]):
                for x, num in enumerate(row):
                    if f"{x},{y}" not in exits and not self.tiles.get(str(num), {}).get("event"):
                        continue
                    event = self._event(raw, x, y, num)
                    if event and event["enabled"]:
                        for t in event["transfers"]:
                            landings[t["map_id"]].add(f"{t['x']},{t['y']}")
        self.boards = {
            ident: _board(raw, self.tiles, landings[ident]) for ident, (_, raw) in self.floors.items()
        }

    def _target(self, floor, x, y, change, direction):
        dst = self._destination(floor["floorId"], change)
        dest = self.floors[dst][1] if dst in self.floors else None
        tx, ty = _position(floor, x, y, change, dest, self.tiles)
        if type(tx) is not int or type(ty) is not int:
            tx = ty = None
        return {"map_id": dst, "x": tx, "y": ty, "direction": direction}

    def _metadata(self, raw, board, order):
        meta = {k: v for k, v in raw.items() if k not in (*order, "events")}
        if board.x:
            meta.update(width=board.size, height=board.size)
            for field in CELL_FIELDS:
                if meta.get(field):
                    local = {}
                    for key, value in meta[field].items():
                        x, y = map(int, key.split(","))
                        if board.contains(x, y):
                            local[f"{x - board.x},{y - board.y}"] = value
                    meta[field] = local
            for key in ("upFloor", "downFloor", "flyPoint"):
                loc = meta.get(key)
                if isinstance(loc, list) and len(loc) == 2:
                    meta[key] = [loc[0] - board.x, loc[1] - board.y]
            for key in ("bg2map", "fg2map"):
                if meta.get(key):
                    meta[key] = crop([meta[key]], board)[0]
            if meta.get("images"):
                meta["images"] = [
                    dict(image, x=image.get("x", 0) - 32 * board.x, y=image.get("y", 0) - 32 * board.y)
                    if isinstance(image, dict)
                    else image
                    for image in meta["images"]
                ]
        # A destination may be cropped even if the source has no border.
        if meta.get("changeFloor"):
            changes = meta["changeFloor"].copy()
            for key, change in changes.items():
                if not change or not change.get("loc"):
                    continue
                dest = self.boards.get(self._destination(raw["floorId"], change))
                if dest and dest.x:
                    x, y = change["loc"]
                    changes[key] = dict(change, loc=[x - dest.x, y - dest.y])
            meta["changeFloor"] = changes
        return meta

    def _event(self, floor, x, y, num):
        coord = f"{x},{y}"
        tile = self.tiles.get(str(num), {})
        entry = (floor.get("events") or {}).get(coord)
        change = (floor.get("changeFloor") or {}).get(coord)
        info = entry if isinstance(entry, dict) else {}
        trigger = info.get("trigger") or tile.get("trigger")
        block = tile.get("id")
        cls = tile.get("cls", "")
        actions = entry if entry is not None else tile.get("event")
        direction = {"upFloor": "up", "downFloor": "down"}.get(block)
        changes = [change] if change else []
        rewards = []
        if not changes and actions:
            for act in _actions(actions, self.common):
                typ = act.get("type")
                if typ == "changeFloor":
                    changes.append(act)
                elif typ == "function":
                    changes.extend(
                        _inserted_transfer(act.get("function", ""), self.tables, floor["floorId"])
                    )
                elif (
                    typ == "setValue"
                    and act.get("name", "").startswith("item:")
                    and act.get("operator", "=") in ("+=", "=")
                    and str(act.get("value", "0")) != "0"
                ):
                    rewards.append(act["name"][5:])
        enemy = item = None
        if changes:
            kind = "stairs" if direction else "transfer"
        elif cls in ("enemys", "enemy48") or trigger == "battle":
            kind, enemy = "enemy", block
        elif cls == "items" or trigger == "getItem":
            kind, item = "item", block
        elif trigger == "openDoor":
            kind = "door"
        elif rewards and not cls.startswith("npc"):
            kind = "item"
            if len(set(rewards)) == 1:
                item = rewards[0]
        elif actions or cls.startswith("npc"):
            kind = "other"
        elif direction or (block or "").endswith("Portal"):
            kind = "unknown"
        else:
            return None
        transfers = []
        for change in changes:
            target = self._target(floor, x, y, change, direction)
            if block in ("upPortal", "downPortal", "leftPortal", "rightPortal"):
                target["portal"] = block
            if target not in transfers:
                transfers.append(target)
        event = {
            "id": coord,
            "x": x,
            "y": y,
            "kind": kind,
            "tile": num,
            "block_id": block,
            "enemy_id": enemy,
            "item_id": item,
            "enabled": info.get("enable") is not False,
            "transfers": transfers,
        }
        if rewards:
            event["rewards"] = rewards
        if entry is not None:
            event["actions"] = entry
        return event

    def extract(self, path, raw):
        ident = raw["floorId"]
        doc = {
            "map_id": ident,
            "name": raw.get("title") or raw.get("name", ident),
            "source": path.name,
            "engine": "H5",
        }
        if not self.boards:
            self._locate_boards()
        board = self.boards[ident]
        if board is None:
            doc.update(raw_map=raw, reason="unresolved_bounds")
            return Floor(path, None, doc, [], "unknown")

        doc["layer_order"] = ["bgmap", "map", "fgmap"]
        n = board.size
        layers = [
            crop([raw[k]], board)[0] if raw.get(k) else [[0] * n for _ in range(n)]
            for k in doc["layer_order"]
        ]
        events = []
        for y, row in enumerate(layers[1]):
            for x, num in enumerate(row):
                event = self._event(raw, x + board.x, y + board.y, num)
                if event:
                    event.update(id=f"{x},{y}", x=x, y=y)
                    for target in event["transfers"]:
                        dest = self.boards.get(target["map_id"])
                        if dest and target["x"] is not None:
                            target["x"] -= dest.x
                            target["y"] -= dest.y
                    events.append(event)
        doc["floor_data"] = self._metadata(raw, board, doc["layer_order"])
        floor = build_floor(path, doc, Board(0, 0, n), layers, events, self.enemies)
        doc["origin"] = [board.x, board.y]
        kinds = {num: terrain(num, self.tiles) for num in {n for row in layers[1] for n in row}}
        doc["terrain"] = [[kinds[num] for num in row] for row in layers[1]]
        for field in ("cannotMove", "cannotMoveIn"):
            for coord, restrictions in (doc["floor_data"].get(field) or {}).items():
                if restrictions and re.fullmatch(r"\d+,\d+", coord):
                    x, y = map(int, coord.split(","))
                    if x < n and y < n and doc["terrain"][y][x] == "ground":
                        doc["terrain"][y][x] = "unknown"
        if ident not in self.order:
            floor.excluded = "unknown"
            doc["reason"] = "unlisted_floor"
        return floor
