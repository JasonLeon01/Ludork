"""Recover the effect of a pickup from static mota-js definitions."""

import math
import re

from . import labels as L

_KEYS = {"yellowKey": L.YKEY, "blueKey": L.BKEY, "redKey": L.RKEY}
_DOORS = {L.YKEY: L.YDOOR, L.BKEY: L.BDOOR, L.RKEY: L.RDOOR}
_EFFECTS = {"atk": L.ATK, "def": L.DEF, "hp": L.HP}
_CHANGE = re.compile(r"\b(?:core\.status\.)?hero\.(\w+)\s*\+=\s*([^;\r\n]+)")
_NUMBER = re.compile(r"(?:\d+\.?\d*|\.\d+)(?:[Ee][+-]?\d+)?")


def _amount(expr, values):
    """Accept only a product of constants, named values and floor ratios."""
    amount = 1.0
    power = 0
    for factor in expr.split("*"):
        factor = factor.strip()
        if factor in ("core.status.thisMap.ratio", "ratio"):
            power += 1
            continue
        if factor.startswith("core.values."):
            value = values.get(factor[12:])
        elif _NUMBER.fullmatch(factor):
            value = float(factor)
        else:
            return None
        if type(value) not in (int, float) or value <= 0:
            return None
        amount *= value
    if power <= 1 and math.isfinite(amount):
        return amount, power
    return None


def _equipment(ident, item, slots):
    equip = item.get("equip")
    slot = equip.get("type") if isinstance(equip, dict) else equip
    if isinstance(slot, int) and 0 <= slot < len(slots):
        slot = slots[slot]
    if slot in ("武器", "剑", "剑类", "weapon") or re.fullmatch(r"sword\d+", ident, re.I):
        return L.WEAPON
    if slot in ("防具", "盾牌", "护甲", "盾", "armor") or re.fullmatch(r"shield\d+", ident, re.I):
        return L.ARMOR
    return L.REWARD


def _item(ident, item, effect, values, slots):
    if ident in _KEYS:
        return _KEYS[ident], None
    if item.get("cls") == "equips" or item.get("equip"):
        return _equipment(ident, item, slots), None
    changes = _CHANGE.findall(effect) if isinstance(effect, str) else []
    if changes:
        stats = {key for key, _ in changes}
        if len(stats) != 1 or changes[0][0] not in _EFFECTS:
            return L.REWARD, None
        kind = _EFFECTS[changes[0][0]]
        if _CHANGE.fullmatch(effect.strip().rstrip(";")):
            return kind, _amount(changes[0][1], values)
        return kind, None
    name = item.get("name") or ""
    if re.search(r"血瓶|血药|生命药水|恢复药|回血药", name):
        return L.HP, None
    if re.search(r"攻击宝石|攻击力宝石|攻宝石", name):
        return L.ATK, None
    if re.search(r"防御宝石|防御力宝石|防宝石", name):
        return L.DEF, None
    return L.REWARD, None


class ItemTable:
    def __init__(self, definitions, data):
        # Older towers put effects in a separate table indexed by item ID.
        entries = definitions.get("items", definitions)
        effects = definitions.get("itemEffect", {})
        values = data.get("values", {})
        slots = data.get("main", {}).get("equipName") or []
        self.items = {}
        for ident, item in entries.items():
            if not isinstance(item, dict):
                continue
            effect = item.get("itemEffect") or effects.get(ident) or ""
            self.items[ident] = _item(ident, item, effect, values, slots)

    def pickup(self, ident, ratio):
        if ident in _KEYS:
            return _KEYS[ident], None
        kind, expression = self.items.get(ident, (L.REWARD, None))
        if not expression:
            return kind, None
        amount, scaled = expression
        if scaled:
            if type(ratio) not in (float, int) or ratio <= 0:
                return kind, None
            amount *= ratio
        return kind, amount if math.isfinite(amount) else None


def door(block, tile):
    keys = (tile.get("doorInfo") or {}).get("keys")
    if isinstance(keys, dict):
        key = next(iter(keys)) if len(keys) == 1 else None
    else:
        key = (block or "").removesuffix("Door") + "Key"
    return _DOORS.get(_KEYS.get(key), L.OTHER_DOOR)
