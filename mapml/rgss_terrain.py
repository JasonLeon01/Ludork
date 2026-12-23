"""Static player passage on cropped RPG Maker XP and VX boards."""

from . import rgss


def _vector(row, name):
    table = row.get(name)
    if not isinstance(table, dict) or table.get("ysize") != 1 or table.get("zsize") != 1:
        return ()
    return table["data"]


def load_terrain(files, xp):
    path = files.get("tilesets" if xp else "system")
    if path is None:
        return {}
    data = rgss.load(path)
    if not xp:
        return {None: (_vector(data, "passages"), None)}
    return {
        index: (_vector(row, "passages"), _vector(row, "priorities"))
        for index, row in enumerate(data)
        if isinstance(row, dict)
    }


def _cell(stack, passages, priorities):
    blocked = 0
    for tile in reversed(stack):
        if not 0 <= tile < len(passages):
            return "unknown"
        flags = passages[tile]
        if priorities is None:
            # VX ignores overhead tiles and separates walking from vehicle passage.
            if flags & 0x10:
                continue
            if not flags & 0x01:
                return "ground"
            return "wall" if any(stack) else "void"

        # In XP every layer can block a direction until priority zero is reached.
        if tile >= len(priorities):
            return "unknown"
        blocked |= flags & 0x0F
        if blocked == 0x0F:
            return "wall" if any(stack) else "void"
        if priorities[tile] == 0:
            break
    if priorities is None:
        return "unknown" if any(stack) else "void"
    return "unknown" if blocked else "ground"


def classify_terrain(doc, tables):
    size = doc["size"]
    key = doc["tileset_id"] if doc["engine"] == "XP" else None
    if key not in tables:
        return [["unknown"] * size for _ in range(size)]
    passages, priorities = tables[key]
    result = []
    for rows in zip(*doc["layers"], strict=True):
        result.append([_cell(stack, passages, priorities) for stack in zip(*rows, strict=True)])
    return result
