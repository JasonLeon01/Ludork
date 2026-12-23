"""Static event classification for RGSS projects. Never evaluate project Ruby."""

import re
from dataclasses import dataclass, field

_UP = re.compile(r"上楼|上樓|上行楼梯|上り階段|up_?(?:stairs?|floor)|(?:stairs?|floor)_?up", re.I)
_DOWN = re.compile(r"下楼|下樓|下行楼梯|下り階段|down_?(?:stairs?|floor)|(?:stairs?|floor)_?down", re.I)
_ENEMY = re.compile(r"怪物|敌人?|敵人?|战斗|戰鬥|戦闘|魔物|enemy|monster|battle|fight(?!er)|boss", re.I)
_ITEM = re.compile(
    r"物品|道具|宝石|寶石|血瓶|药水|藥水|药瓶|钥匙|鑰匙|装备|寶箱|宝箱|宝物|"
    r"item|potion|bottle|gem|jewel|(?:red|blue|yellow)?key|pickup|chest",
    re.I,
)
_DOOR = re.compile(r"开门|開門|[黄黃红紅蓝藍绿綠铁鐵石暗]色?[门門]|^[门門]|door|扉", re.I)
_KEY = re.compile(r"钥匙|鑰匙|鍵|key", re.I)
_TRANSFER = re.compile(r"传送|傳送|转移|移动场所|場所移動|transfer|teleport|warp", re.I)
_OTHER = re.compile(r"剧情|對話|对话|商店|商人|商铺|老人|公主|npc|shop|dialog|story", re.I)
_DEF = re.compile(
    r"^[ \t]*def\s+(?:self\.)?(\w+)[ \t]*(?:\(([^)\n]*)\))?[^;\n]*[;\n]"
    r"(.*?)(?=^[ \t]*(?:end\b|def\b)|\Z)",
    re.M | re.S,
)
_CALL = re.compile(r"(?<![\w$])(\w+)\s*\(([^()]*)\)")
_BARE_CALL = re.compile(r"(?:[\w$@]+\.)*(\w+)(?:\s+([^()]+))?")
_VARIABLE = re.compile(r"\$game_variables\s*\[\s*(\d{1,12})\s*]")
_ASSIGN = re.compile(r"(\$game_variables\s*\[\s*\d+\s*]|\w+)\s*=(?!=)\s*(.+)")
_ENEMY_REF = re.compile(r"\$data_enemies\s*\[\s*(\w+|\$game_variables\[\d+])\s*]")
_LITERALS = re.compile(r"""#[^\n]*|"(?:[^"\\\n]|\\.)*"|'(?:[^'\\\n]|\\.)*'""")


def _index(records):
    return {row.get("id", i): row for i, row in enumerate(records) if row}


def _names(index):
    ids = {}
    for number, entry in index.items():
        name = entry.get("name", "").strip().casefold()
        if name:
            ids[name] = number if name not in ids else None
    return ids


def _commands(commands):
    """Join script continuations before looking for calls or arguments."""
    pos = 0
    while pos < len(commands):
        command = commands[pos]
        pos += 1
        code, params = command.get("code"), command.get("parameters", [])
        if code == 355 and params:
            lines = [str(params[0])]
            while pos < len(commands) and commands[pos].get("code") == 655:
                lines.extend(map(str, commands[pos].get("parameters", [])))
                pos += 1
            params = ["\n".join(lines)]
        yield code, params


def _common_gains(commands, variables):
    """Match a literal selector and a simple, unconditional effect inside that case."""
    active = False
    increment = None
    for command in commands:
        code, p = command["code"], command.get("parameters", ())
        depth = command.get("indent", 0)
        if depth == 0:
            active = (
                code == 111
                and len(p) == 5
                and p[0] == 1
                and p[2] == p[4] == 0
                and type(p[3]) is int
                and variables.get(p[1]) == p[3]
            )
            increment = None
        elif active and depth == 1 and code == 122 and len(p) >= 5 and p[0] == p[1]:
            increment = p[4] if p[2] == 1 and p[3] == 0 else None
        elif active and depth == 1 and code == 355 and p and isinstance(p[0], str):
            script = p[0].strip()
            heal = re.fullmatch(r"\$game_mota\.heal_hp\(\s*(\d{1,12})\s*\)", script)
            if heal:
                yield "hp", int(heal[1])
            change = re.fullmatch(
                r'\$game_variables\[\d+]\.push\(\[[\d, ]+"(攻击|攻擊|防御|防禦)\+(\d{1,12})"\]\)', script
            )
            if change and int(change[2]) == increment:
                yield ("atk" if change[1].startswith("攻") else "def"), increment
            increment = None


@dataclass
class _Trace:
    kinds: set = field(default_factory=set)
    evidence: list = field(default_factory=list)
    enemies: set = field(default_factory=set)
    items: set = field(default_factory=set)
    consumed_keys: set = field(default_factory=set)
    gains: list = field(default_factory=list)
    directions: set = field(default_factory=set)
    transfers: list = field(default_factory=list)
    budget: int = 10000

    def note(self, kind, source):
        self.kinds.add(kind)
        if len(self.evidence) < 32 and source not in self.evidence:
            self.evidence.append(source)

    def result(self):
        # A battle can also grant an item, and a door can consume a key.
        order = ("other", "enemy", "door", "stairs", "transfer", "item")
        kind = next((k for k in order if k in self.kinds), "unknown")
        direction = next(iter(self.directions)) if len(self.directions) == 1 else None
        transfers = []
        if kind in ("stairs", "transfer"):
            for map_id, x, y in dict.fromkeys(self.transfers):
                transfers.append(dict(map_id=map_id, x=x, y=y, direction=direction))
        result = {
            "kind": kind,
            "enemy_id": next(iter(self.enemies)) if kind == "enemy" and len(self.enemies) == 1 else None,
            "item_id": next(iter(self.items)) if kind == "item" and len(self.items) == 1 else None,
            "transfers": transfers,
            "evidence": self.evidence,
        }
        if kind == "door" and len(self.consumed_keys) == 1:
            result["consumed_key_id"] = next(iter(self.consumed_keys))
        if kind == "item" and self.gains:
            result["pickup_gains"] = self.gains
        return result


class EventAnalyzer:
    def __init__(self, common_events, scripts, enemies, items, troops=(), xp=True):
        self.common = _index(common_events)
        self.named_battles = {
            ident
            for ident, event in self.common.items()
            if _ENEMY.search(event.get("name") or "")
            and any(
                code == 355
                and params
                and isinstance(params[0], str)
                and re.search(r"@event_id\s*]\s*\.event\.name\[6,\s*3\]", params[0])
                for code, params in _commands(event.get("list", []))
            )
        }
        self.troops = _index(troops)
        self.xp = xp
        self.enemies = enemies
        self.items = _index(items)
        self.enemy_names = _names(self.enemies)
        self.item_names = _names(self.items)
        self.methods = {}
        for script in scripts:
            for name, args, body in _DEF.findall(script["source"]):
                signature = [a.partition("=")[0].strip() for a in args.split(",") if a.strip()]
                self.methods[name] = (signature, body)

    def _label(self, text, trace, source):
        if not text:
            return
        text = text.strip().casefold()
        clue = f"{source}: {text[:80]}"
        if self.item_names.get(text):
            trace.note("item", clue)
            trace.items.add(self.item_names[text])
        elif text in self.enemy_names or _ENEMY.search(text):
            # Some pickup routines call a shared monster visibility check.
            if (
                "item" in trace.kinds
                and source.startswith(("comment", "common "))
                and re.search(r"判断|判斷|预判|預判|显示怪物图形|顯示怪物圖形", text)
            ):
                return
            trace.note("enemy", clue)
            match = re.search(
                r"(?:怪物|敌人?|敵人?|enemy|monster|battle)(?:_?id)?[\s_:#=-]*(\d{1,12})", text
            )
            number = self.enemy_names.get(text) or (int(match[1]) if match else None)
            # Sprite sheet numbers (e.g. 032-Monster02) are not database IDs.
            if number in self.enemies and source != "graphic":
                trace.enemies.add(number)
        elif _UP.search(text) or _DOWN.search(text):
            trace.note("stairs", clue)
            trace.directions.add("up" if _UP.search(text) else "down")
        elif re.search(r"楼梯|樓梯|階段|stairs?", text):
            trace.note("stairs", clue)
        elif _TRANSFER.search(text):
            trace.note("transfer", clue)
        elif _DOOR.search(text):
            trace.note("door", clue)
        elif _OTHER.search(text):
            if not (source.startswith(("common ", "comment")) and "enemy" in trace.kinds):
                trace.note("other", clue)
        elif _ITEM.search(text):
            trace.note("item", clue)

    def analyze(self, event):
        trace = _Trace()
        self._label(event.get("name"), trace, "name")
        for page in event.get("pages", []):
            self._label((page.get("graphic") or {}).get("character_name"), trace, "graphic")
            self._scan(page.get("list", []), trace, {}, ())
        # Shared battle code can reference many enemies, but these dispatchers
        # explicitly read the three digits following the two-character prefix.
        match = re.match(r"怪物([0-9]{3})(?![0-9])", event.get("name") or "")
        if (
            match
            and int(match[1]) in self.enemies
            and any(
                code == 117 and params and params[0] in self.named_battles
                for page in event.get("pages", [])
                for code, params in _commands(page.get("list", []))
            )
        ):
            trace.enemies = {int(match[1])}
        return trace.result()

    def _troop_enemy(self, params, variables):
        # XP takes the troop directly. VX prefixes its ID with the addressing mode.
        if self.xp and params:
            troop_id = params[0]
        elif not self.xp and len(params) >= 2 and params[0] in (0, 1):
            troop_id = params[1] if params[0] == 0 else variables.get(params[1])
        else:
            return None
        members = self.troops.get(troop_id, {}).get("members", [])
        if len(members) == 1 and members[0] and not members[0].get("hidden"):
            number = members[0].get("enemy_id")
            if number in self.enemies:
                return number
        return None

    def _scan(self, commands, trace, variables, stack):
        for code, p in _commands(commands):
            trace.budget -= 1
            if trace.budget < 0:
                return
            if code == 117 and p:
                ref = p[0]
                common = self.common.get(ref)
                if common and ref not in stack and len(stack) < 24:
                    self._label(common.get("name"), trace, f"common {ref}")
                    body = common.get("list", [])
                    if not stack and variables and "item" in trace.kinds and len(body) <= trace.budget:
                        trace.gains.extend(_common_gains(body, variables))
                    self._scan(body, trace, variables, stack + (ref,))
            elif code == 122 and len(p) >= 5:
                start, end, op, mode, operand = p[:5]
                value = operand if mode == 0 else variables.get(operand) if mode == 1 else None
                if end - start < 1024:
                    for key in range(start, end + 1):
                        variables[key] = value if op == 0 and type(value) is int else None
                else:
                    variables.clear()
            elif code in (411, 412):
                variables.clear()  # Never propagate a conditional assignment past a branch.
            elif code == 201 and len(p) >= 4:
                # The fifth parameter is sprite facing, not the stair direction.
                dest = tuple(v if p[0] == 0 else variables.get(v) for v in p[1:4])
                trace.note("transfer", "201")
                trace.transfers.append(dest)
            elif code == 301:
                trace.note("enemy", "301")
                trace.enemies.add(self._troop_enemy(p, variables))
            elif code in (126, 127, 128) and len(p) >= 2:
                if p[1] == 0:
                    trace.note("item", f"{code} +{p[0]}")
                    if code == 126:
                        trace.items.add(p[0])
                elif code == 126 and _KEY.search(self.items.get(p[0], {}).get("name", "")):
                    trace.note("door", f"126 -{p[0]}")
                    trace.consumed_keys.add(p[0])
            elif code == 355 and p:
                self._script(p[0], trace, variables, {}, ())
            elif code in (108, 408) and p:
                self._label(p[0], trace, "comment")

    def _script(self, source, trace, variables, local, stack):
        def resolve(expr):
            expr = expr.strip()
            var = _VARIABLE.fullmatch(expr)
            if var:
                return variables.get(int(var[1]))
            return int(expr) if re.fullmatch(r"-?\d{1,12}", expr) else local.get(expr)

        # Only follow literal calls, simple variable bindings and their wrappers.
        source = _LITERALS.sub(" ", source)
        source = re.sub(r"([,(])\s*\n", r"\1", source)
        for line in re.split(r";|\n(?![ \t]*\))", source):
            trace.budget -= 1
            if trace.budget < 0:
                return
            assign = _ASSIGN.fullmatch(line.strip())
            if assign:
                name, expr = assign.groups()
                value = resolve(expr)
                var = _VARIABLE.fullmatch(name)
                if var:
                    variables[int(var[1])] = value
                else:
                    local[name] = value
                    if name in ("enemy_id", "monster_id") and value in self.enemies:
                        trace.note("enemy", name)
                        trace.enemies.add(value)
            for ref in _ENEMY_REF.finditer(line):
                trace.note("enemy", "$data_enemies")
                number = resolve(ref[1])
                if number in self.enemies:
                    trace.enemies.add(number)
            bare = _BARE_CALL.fullmatch(line.strip()) if not assign else None
            calls = [(bare[1], bare[2] or "")] if bare else _CALL.findall(line)
            for name, args in calls:
                values = [resolve(a) for a in args.split(",")]
                first = values[0]
                if _ENEMY.search(name):
                    trace.note("enemy", f"script: {name}")
                    if first in self.enemies:
                        trace.enemies.add(first)
                        continue
                elif _DOOR.search(name):
                    trace.note("door", f"script: {name}")
                elif _TRANSFER.search(name) or _UP.search(name) or _DOWN.search(name):
                    self._label(name, trace, "script")
                    if len(values) >= 3:
                        trace.transfers.append(tuple(values[:3]))
                        continue
                elif name in (
                    "gain_item",
                    "gain_weapon",
                    "gain_armor",
                    "get_item",
                    "pickup",
                    "lose_item",
                ):
                    item_ref = re.match(r"\s*\$data_items\[(.+?)]\s*(?:,|$)", args)
                    number = resolve(item_ref[1]) if item_ref else first
                    if name == "lose_item" or (
                        len(values) > 1 and values[1] is not None and values[1] < 0
                    ):
                        if _KEY.search(self.items.get(number, {}).get("name", "")):
                            trace.note("door", f"script: {name}")
                            trace.consumed_keys.add(number)
                    else:
                        trace.note("item", f"script: {name}")
                        if name not in ("gain_armor", "gain_weapon") and number in self.items:
                            trace.items.add(number)
                    continue
                if name in self.methods and name not in stack and len(stack) < 8:
                    signature, body = self.methods[name]
                    self._script(
                        body,
                        trace,
                        variables,
                        dict(zip(signature, values, strict=False)),
                        stack + (name,),
                    )
