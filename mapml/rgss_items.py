"""Recover definite XP/VX pickup and door labels without executing project scripts."""

import re

from . import labels as L
from .events import _commands, _index, _LITERALS

_COLORS = (
    ("黄|黃|yellow", L.YKEY, L.YDOOR),
    ("蓝|藍|blue", L.BKEY, L.BDOOR),
    ("红|紅|red", L.RKEY, L.RDOOR),
)
_KEY = r"钥匙|鑰匙|鍵|key"
_DOOR = r"门|門|扉|door"
_NAMES = (
    (r"^(?:武器|劍|剑|sword|weapon)$", L.WEAPON),
    (r"^(?:防具|盾牌|盾|shield|armor)$", L.ARMOR),
    (r"血瓶|血藥|血药|回血药|生命[药藥瓶]|回復藥|恢复药|hppotion|healingpotion", L.HP),
    (r"(?:攻击|攻擊|攻|atk|attack)力?(?:宝石|寶石|gem|jewel|[+＋])", L.ATK),
    (r"(?<!魔)(?:防御|防禦|防|def|defense)力?(?:宝石|寶石|gem|jewel|[+＋])", L.DEF),
)
_STATS = {"hp": L.HP, "atk": L.ATK, "pdef": L.DEF, "def": L.DEF}
_GAIN = re.compile(
    r"(?:\$game_actors\[\d+]|\$game_party\.(?:actors|members)\[\d+]|@?actor|hero)"
    r"\.(hp|atk|pdef|def)\s*\+=\s*(.+)"
)


def _names(text, door):
    text = re.sub(r"[\s_\-]+", "", text.casefold())
    noun = f"{_KEY}|{_DOOR}" if door else _KEY
    for color, key, gate in _COLORS:
        if re.search(rf"(?:{color})色?(?:{noun})|(?:{noun})(?:{color})", text):
            yield gate if door else key
    if door:
        if re.search(
            r"(?:铁|鐵|石|牢|暗|绿|綠|机关|機關|green|iron|stone)色?(?:门|門|扉|door)", text
        ):
            yield L.OTHER_DOOR
    else:
        for pattern, label in _NAMES:
            if re.search(pattern, text):
                yield label


def _gains(event, xp):
    for stat, amount in event.get("pickup_gains", ()):
        yield _STATS[stat], amount
    for page in event.get("pages", ()):
        for code, p in _commands(page.get("list", ())):
            if code == 311:
                # Some projects prefix the actor ID with its addressing mode.
                offset = 2 if not xp and len(p) == 6 else 1
                if len(p) >= offset + 3 and p[offset] == 0:
                    yield L.HP, p[offset + 2] if p[offset + 1] == 0 else None
            elif code == 355 and p and isinstance(p[0], str):
                for line in re.split(r"[;\n]", _LITERALS.sub(" ", p[0])):
                    match = _GAIN.fullmatch(line.strip())
                    if match:
                        stat, expr = match.groups()
                        yield _STATS[stat], int(expr) if re.fullmatch(r"\d{1,12}", expr) else None


def annotate(events, items, xp):
    by_id = _index(items)
    for event in events:
        if event["kind"] not in ("item", "door") or not event.get("enabled", True):
            continue
        door = event["kind"] == "door"
        names = [event.get("name") or ""]
        labels = set()
        clues = event.get("evidence", ())
        # A shared dispatcher may contain mutually exclusive inventory and equipment grants.
        mixed = "script: gain_item" in clues
        for clue in clues:
            if clue.startswith(("graphic:", "script:")):
                names.append(clue.partition(":")[2])
            if door or mixed:
                continue
            if clue.startswith(("127 +", "script: gain_weapon")):
                labels.add(L.WEAPON)
            if clue.startswith(("128 +", "script: gain_armor")):
                labels.add(L.ARMOR)
        amount = None
        if door:
            key = by_id.get(event.get("consumed_key_id"), {})
            names.append(key.get("name") or "")
        else:
            item = by_id.get(event.get("item_id"), {})
            names.append(item.get("name") or "")
            description = item.get("description") or ""
            if re.search(r"增加(?:勇士的?)?(?:攻击|攻擊)", description):
                labels.add(L.ATK)
            if re.search(r"增加(?:勇士的?)?(?:防御|防禦)", description):
                labels.add(L.DEF)
            gains = list(_gains(event, xp))
            if gains:
                labels.update(label for label, _ in gains)
                if len(gains) == 1:
                    amount = gains[0][1]
            elif (
                item.get("consumable") is True
                and item.get("occasion") != 3
                and item.get("scope") != 0
            ):
                hp = item.get("recover_hp" if xp else "hp_recovery")
                if type(hp) is int and hp > 0:
                    labels.add(L.HP)
                    rate = item.get("recover_hp_rate" if xp else "hp_recovery_rate")
                    if not rate and not item.get("common_event_id") and not item.get("variance"):
                        amount = hp
        for name in names:
            labels.update(_names(name, door))
        if len(labels) == 1:
            event["rm_label"] = labels.pop()
            if type(amount) is int and amount > 0:
                event["rm_amount"] = amount
