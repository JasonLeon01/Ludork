"""Read unpacked mota-js projects as data. Never run the project's JavaScript."""

import json
import re

import pyjson5

from .floors import Floor, build_floor
from .terrain import Board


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
        raise ValueError("预期 H5 对象数据")
    return value


def read_source(path):
    return path.read_text(encoding="utf-8-sig")


def read_object(path):
    return _object(read_source(path))


def read_floor(path):
    if "sample" in path.stem.casefold():
        return None
    floor = read_object(path)
    if any("sample" in str(floor.get(key, "")).casefold() for key in ("floorId", "title", "name")):
        return None
    return floor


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
            for ident, row in _object(assets["enemys"]).items()
        }
        data = _object(assets["data"])
        self.order = data["main"]["floorIds"]
        self.tables = _static_tables(data.get("firstData", {}).get("startText", []))
        self.scripts = [
            {"id": key, "name": key + ".js", "source": value}
            for key, value in assets.items()
            if key not in ("events", "enemys")
        ]
        self.floors = {}

    def register(self, path, raw):
        ident = raw["floorId"]
        if ident in self.floors:
            if self.floors[ident][0].stem == ident:
                return
            if path.stem != ident:
                raise ValueError(f"重复楼层 ID {ident}")
        self.floors[ident] = (path, raw)

    def _target(self, floor, x, y, change, direction):
        ident = floor["floorId"]
        dst = change.get("floorId") or ":now"
        if dst in (":before", ":next") and ident in self.order:
            index = self.order.index(ident) + (1 if dst == ":next" else -1)
            dst = self.order[index] if 0 <= index < len(self.order) else ident
        elif dst == ":now":
            dst = ident
        dest = self.floors[dst][1] if dst in self.floors else None
        tx, ty = _position(floor, x, y, change, dest, self.tiles)
        if type(tx) is not int or type(ty) is not int:
            tx = ty = None
        return {"map_id": dst, "x": tx, "y": ty, "direction": direction}

    def _event(self, floor, x, y, num):
        coord = f"{x},{y}"
        tile = self.tiles.get(str(num), {})
        entry = floor.get("events", {}).get(coord)
        change = floor.get("changeFloor", {}).get(coord)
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
        grid = raw["map"]
        n = len(grid)
        if (
            n not in (11, 13)
            or any(raw.get(k, n) != n for k in ("width", "height"))
            or any(len(row) != n for row in grid)
        ):
            doc.update(raw_map=raw, reason="unresolved_bounds")
            return Floor(path, None, doc, [], "unknown")

        # The H5 grid already has gameplay coordinates, including playable edges.
        board = Board(0, 0, n)
        events = []
        for y, row in enumerate(grid):
            for x, num in enumerate(row):
                event = self._event(raw, x, y, num)
                if event:
                    events.append(event)
        doc["layer_order"] = ["bgmap", "map", "fgmap"]
        layers = [raw.get(k) or [[0] * n for _ in range(n)] for k in doc["layer_order"]]
        doc["floor_data"] = {k: v for k, v in raw.items() if k not in (*doc["layer_order"], "events")}
        floor = build_floor(path, doc, board, layers, events, self.enemies)
        if ident not in self.order:
            floor.excluded = "unknown"
            doc["reason"] = "unlisted_floor"
        return floor
