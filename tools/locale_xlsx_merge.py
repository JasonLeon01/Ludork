from __future__ import annotations

from pathlib import Path, PurePosixPath
import xml.etree.ElementTree as ET
import zipfile

_MAIN_NS = "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
_OFFICE_REL_NS = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
_PKG_REL_NS = "http://schemas.openxmlformats.org/package/2006/relationships"
_CONTENT_TYPES_NS = "http://schemas.openxmlformats.org/package/2006/content-types"
_XML_NS = "http://www.w3.org/XML/1998/namespace"
_FIXED_ZIP_TIME = (2020, 1, 1, 0, 0, 0)


def is_locale_workbook_path(relative: str) -> bool:
    folded = PurePosixPath(relative.replace("\\", "/").casefold())
    return (
        len(folded.parts) == 3
        and folded.parts[0] == "data"
        and folded.parts[1] == "locale"
        and folded.suffix == ".xlsx"
        and not folded.name.startswith((".", "~$"))
    )


def _local_name(tag: str) -> str:
    return tag.rsplit("}", 1)[-1]


def _attr(element: ET.Element, name: str) -> str | None:
    for key, value in element.attrib.items():
        if _local_name(key) == name:
            return value
    return None


def _parse_column(ref: str | None, fallback: int) -> int:
    if not ref:
        return fallback
    column = 0
    count = 0
    for ch in ref:
        if not ch.isalpha():
            break
        column = column * 26 + (ord(ch.upper()) - ord("A") + 1)
        count += 1
    return fallback if count == 0 or column <= 0 else column


def _column_name(column: int) -> str:
    chars: list[str] = []
    current = column
    while current > 0:
        remainder = (current - 1) % 26
        chars.append(chr(ord("A") + remainder))
        current = (current - 1) // 26
    return "".join(reversed(chars))


def _resolve_archive_path(base_path: str, target: str) -> str:
    normalized = target.replace("\\", "/")
    if normalized.startswith("/"):
        return normalized.lstrip("/")
    parent = PurePosixPath(base_path).parent
    parts: list[str] = []
    for part in (parent / normalized).parts:
        if part in ("", "."):
            continue
        if part == "..":
            if parts:
                parts.pop()
        else:
            parts.append(part)
    return "/".join(parts)


def _read_shared_strings(archive: zipfile.ZipFile, rels: dict[str, tuple[str, str]]) -> list[str]:
    for rel_type, target in rels.values():
        if rel_type.endswith("/sharedStrings"):
            entry = _resolve_archive_path("xl/workbook.xml", target)
            if entry in archive.namelist():
                root = ET.fromstring(archive.read(entry))
                strings: list[str] = []
                for item in root:
                    if _local_name(item.tag) != "si":
                        continue
                    parts = [elem.text or "" for elem in item.iter() if _local_name(elem.tag) == "t"]
                    strings.append("".join(parts))
                return strings
    return []


def _cell_text(cell: ET.Element, shared_strings: list[str]) -> str | None:
    cell_type = _attr(cell, "t") or ""
    if cell_type == "inlineStr":
        for child in cell:
            if _local_name(child.tag) == "is":
                return "".join(elem.text or "" for elem in child.iter() if _local_name(elem.tag) == "t")
        return ""
    value_elem = next((child for child in cell if _local_name(child.tag) == "v"), None)
    if value_elem is None or value_elem.text is None:
        formula_elem = next((child for child in cell if _local_name(child.tag) == "f"), None)
        if formula_elem is not None and formula_elem.text:
            return formula_elem.text.lstrip("=")
        return None
    raw = value_elem.text
    if cell_type == "s":
        index = int(raw)
        return shared_strings[index] if 0 <= index < len(shared_strings) else ""
    if cell_type == "b":
        return "true" if raw == "1" else "false"
    return raw


def read_structured(workbook_path: Path) -> list[tuple[str, list[str], list[tuple[str, dict[str, str]]]]]:
    with zipfile.ZipFile(workbook_path, "r") as archive:
        wb_root = ET.fromstring(archive.read("xl/workbook.xml"))
        rel_root = ET.fromstring(archive.read("xl/_rels/workbook.xml.rels"))
        rels: dict[str, tuple[str, str]] = {}
        for rel in rel_root:
            if _local_name(rel.tag) != "Relationship":
                continue
            rel_id = _attr(rel, "Id") or ""
            rel_type = _attr(rel, "Type") or ""
            target = _attr(rel, "Target") or ""
            if (_attr(rel, "TargetMode") or "").lower() != "external":
                rels[rel_id] = (rel_type, target)
        shared_strings = _read_shared_strings(archive, rels)

        sheets: list[tuple[str, list[str], list[tuple[str, dict[str, str]]]]] = []
        for sheet in wb_root.iter():
            if _local_name(sheet.tag) != "sheet":
                continue
            sheet_name = _attr(sheet, "name") or ""
            rel_id = _attr(sheet, "id") or ""
            if rel_id not in rels:
                continue
            rel_type, target = rels[rel_id]
            if not rel_type.endswith("/worksheet"):
                continue
            ws_path = _resolve_archive_path("xl/workbook.xml", target)
            ws_root = ET.fromstring(archive.read(ws_path))
            sheet_data = next((e for e in ws_root.iter() if _local_name(e.tag) == "sheetData"), None)
            if sheet_data is None:
                continue

            parsed_rows: list[tuple[int, dict[int, str | None]]] = []
            next_row = 1
            for row_elem in sheet_data:
                if _local_name(row_elem.tag) != "row":
                    continue
                row_num_text = _attr(row_elem, "r")
                row_num = int(row_num_text) if row_num_text and row_num_text.isdigit() else next_row
                next_row = row_num + 1
                cells: dict[int, str | None] = {}
                next_col = 1
                for cell in row_elem:
                    if _local_name(cell.tag) != "c":
                        continue
                    col = _parse_column(_attr(cell, "r"), next_col)
                    next_col = col + 1
                    cells[col] = _cell_text(cell, shared_strings)
                parsed_rows.append((row_num, cells))

            header = next((cells for num, cells in parsed_rows if num == 1), None)
            if not header or (header.get(1) or "").strip().lower() != "id":
                raise ValueError(f"Worksheet '{sheet_name}' in {workbook_path} must have 'ID' in cell A1.")
            languages: list[tuple[int, str]] = []
            ordered_languages: list[str] = []
            seen_langs: set[str] = set()
            for col in sorted(header):
                if col < 2:
                    continue
                lang = (header[col] or "").strip()
                if not lang:
                    continue
                languages.append((col, lang))
                if lang not in seen_langs:
                    seen_langs.add(lang)
                    ordered_languages.append(lang)
            if not languages:
                raise ValueError(f"Worksheet '{sheet_name}' in {workbook_path} has no language columns.")

            rows: list[tuple[str, dict[str, str]]] = []
            for num, cells in parsed_rows:
                if num <= 1:
                    continue
                raw_id = cells.get(1)
                if not raw_id or not raw_id.strip():
                    continue
                row_id = raw_id.strip()
                values: dict[str, str] = {}
                for col, lang in languages:
                    val = cells.get(col)
                    if val is not None:
                        values[lang] = val
                rows.append((row_id, values))
            sheets.append((sheet_name, ordered_languages, rows))
        if not sheets:
            raise ValueError(f"Locale workbook contains no worksheets: {workbook_path}")
        return sheets


def _write_xml_entry(archive: zipfile.ZipFile, entry_path: str, root: ET.Element) -> None:
    info = zipfile.ZipInfo(entry_path, date_time=_FIXED_ZIP_TIME)
    info.compress_type = zipfile.ZIP_DEFLATED
    data = b'<?xml version="1.0" encoding="utf-8" standalone="yes"?>' + ET.tostring(root, encoding="utf-8")
    archive.writestr(info, data)


def _inline_cell(col: int, row: int, text: str) -> ET.Element:
    cell = ET.Element(f"{{{_MAIN_NS}}}c", {"r": f"{_column_name(col)}{row}", "t": "inlineStr"})
    is_elem = ET.SubElement(cell, f"{{{_MAIN_NS}}}is")
    t_elem = ET.SubElement(is_elem, f"{{{_MAIN_NS}}}t")
    if text and (text[0].isspace() or text[-1].isspace()):
        t_elem.set(f"{{{_XML_NS}}}space", "preserve")
    t_elem.text = text
    return cell


def write_structured(
    destination: Path,
    languages: list[str],
    sheets: list[tuple[str, list[tuple[str, dict[str, str]]]]],
) -> None:
    ET.register_namespace("", _MAIN_NS)
    ET.register_namespace("r", _OFFICE_REL_NS)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(destination, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        types = ET.Element(f"{{{_CONTENT_TYPES_NS}}}Types")
        ET.SubElement(types, f"{{{_CONTENT_TYPES_NS}}}Default", {
            "Extension": "rels",
            "ContentType": "application/vnd.openxmlformats-package.relationships+xml",
        })
        ET.SubElement(types, f"{{{_CONTENT_TYPES_NS}}}Default", {
            "Extension": "xml",
            "ContentType": "application/xml",
        })
        ET.SubElement(types, f"{{{_CONTENT_TYPES_NS}}}Override", {
            "PartName": "/xl/workbook.xml",
            "ContentType": "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml",
        })
        ET.SubElement(types, f"{{{_CONTENT_TYPES_NS}}}Override", {
            "PartName": "/xl/styles.xml",
            "ContentType": "application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml",
        })
        for idx in range(1, len(sheets) + 1):
            ET.SubElement(types, f"{{{_CONTENT_TYPES_NS}}}Override", {
                "PartName": f"/xl/worksheets/sheet{idx}.xml",
                "ContentType": "application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml",
            })
        _write_xml_entry(archive, "[Content_Types].xml", types)

        root_rels = ET.Element(f"{{{_PKG_REL_NS}}}Relationships")
        ET.SubElement(root_rels, f"{{{_PKG_REL_NS}}}Relationship", {
            "Id": "rId1",
            "Type": "http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument",
            "Target": "xl/workbook.xml",
        })
        _write_xml_entry(archive, "_rels/.rels", root_rels)

        wb = ET.Element(f"{{{_MAIN_NS}}}workbook")
        sheets_elem = ET.SubElement(wb, f"{{{_MAIN_NS}}}sheets")
        wb_rels = ET.Element(f"{{{_PKG_REL_NS}}}Relationships")
        for idx, (sheet_name, _) in enumerate(sheets, start=1):
            ET.SubElement(sheets_elem, f"{{{_MAIN_NS}}}sheet", {
                "name": sheet_name,
                "sheetId": str(idx),
                f"{{{_OFFICE_REL_NS}}}id": f"rId{idx}",
            })
            ET.SubElement(wb_rels, f"{{{_PKG_REL_NS}}}Relationship", {
                "Id": f"rId{idx}",
                "Type": "http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet",
                "Target": f"worksheets/sheet{idx}.xml",
            })
        ET.SubElement(wb_rels, f"{{{_PKG_REL_NS}}}Relationship", {
            "Id": f"rId{len(sheets) + 1}",
            "Type": "http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles",
            "Target": "styles.xml",
        })
        _write_xml_entry(archive, "xl/workbook.xml", wb)
        _write_xml_entry(archive, "xl/_rels/workbook.xml.rels", wb_rels)

        styles = ET.Element(f"{{{_MAIN_NS}}}styleSheet")
        ET.SubElement(ET.SubElement(styles, f"{{{_MAIN_NS}}}fonts", {"count": "1"}), f"{{{_MAIN_NS}}}font")
        fill = ET.SubElement(ET.SubElement(styles, f"{{{_MAIN_NS}}}fills", {"count": "1"}), f"{{{_MAIN_NS}}}fill")
        ET.SubElement(fill, f"{{{_MAIN_NS}}}patternFill", {"patternType": "none"})
        ET.SubElement(ET.SubElement(styles, f"{{{_MAIN_NS}}}borders", {"count": "1"}), f"{{{_MAIN_NS}}}border")
        ET.SubElement(
            ET.SubElement(styles, f"{{{_MAIN_NS}}}cellStyleXfs", {"count": "1"}),
            f"{{{_MAIN_NS}}}xf",
            {"numFmtId": "0", "fontId": "0", "fillId": "0", "borderId": "0"},
        )
        ET.SubElement(
            ET.SubElement(styles, f"{{{_MAIN_NS}}}cellXfs", {"count": "1"}),
            f"{{{_MAIN_NS}}}xf",
            {"numFmtId": "0", "fontId": "0", "fillId": "0", "borderId": "0", "xfId": "0"},
        )
        _write_xml_entry(archive, "xl/styles.xml", styles)

        for idx, (_, rows) in enumerate(sheets, start=1):
            ws = ET.Element(f"{{{_MAIN_NS}}}worksheet")
            sheet_data = ET.SubElement(ws, f"{{{_MAIN_NS}}}sheetData")
            header = ET.SubElement(sheet_data, f"{{{_MAIN_NS}}}row", {"r": "1"})
            header.append(_inline_cell(1, 1, "ID"))
            for col_idx, lang in enumerate(languages, start=2):
                header.append(_inline_cell(col_idx, 1, lang))
            for row_idx, (row_id, values) in enumerate(rows, start=2):
                row_elem = ET.SubElement(sheet_data, f"{{{_MAIN_NS}}}row", {"r": str(row_idx)})
                row_elem.append(_inline_cell(1, row_idx, row_id))
                for col_idx, lang in enumerate(languages, start=2):
                    val = values.get(lang, "")
                    if val:
                        row_elem.append(_inline_cell(col_idx, row_idx, val))
            _write_xml_entry(archive, f"xl/worksheets/sheet{idx}.xml", ws)


def merge_workbooks(base_path: Path, overlay_path: Path, destination: Path) -> None:
    base_sheets = read_structured(base_path)
    overlay_sheets = read_structured(overlay_path)

    all_languages: list[str] = []
    seen_langs: set[str] = set()
    for _, langs, _ in [*base_sheets, *overlay_sheets]:
        for lang in langs:
            if lang not in seen_langs:
                seen_langs.add(lang)
                all_languages.append(lang)

    merged_sheets: list[tuple[str, list[tuple[str, dict[str, str]]]]] = []
    sheets_by_key: dict[str, list[tuple[str, dict[str, str]]]] = {}
    rows_by_id: dict[str, dict[str, str]] = {}

    def get_sheet(name: str) -> list[tuple[str, dict[str, str]]]:
        key = name.casefold()
        if key not in sheets_by_key:
            bucket: list[tuple[str, dict[str, str]]] = []
            sheets_by_key[key] = bucket
            merged_sheets.append((name, bucket))
        return sheets_by_key[key]

    def apply_values(target: dict[str, str], source: dict[str, str]) -> None:
        for lang, val in source.items():
            if val != "" or lang not in target:
                target[lang] = val

    for sheet_name, _, rows in base_sheets:
        bucket = get_sheet(sheet_name)
        for row_id, values in rows:
            if row_id in rows_by_id:
                apply_values(rows_by_id[row_id], values)
            else:
                copied = dict(values)
                rows_by_id[row_id] = copied
                bucket.append((row_id, copied))

    for sheet_name, _, rows in overlay_sheets:
        bucket = get_sheet(sheet_name)
        for row_id, values in rows:
            if row_id in rows_by_id:
                apply_values(rows_by_id[row_id], values)
            else:
                copied = dict(values)
                rows_by_id[row_id] = copied
                bucket.append((row_id, copied))

    write_structured(destination, all_languages, merged_sheets)


def diff_workbook(base_path: Path, merged_path: Path, destination: Path) -> None:
    base_sheets = read_structured(base_path)
    merged_sheets = read_structured(merged_path)

    base_by_id: dict[str, dict[str, str]] = {}
    for _, _, rows in base_sheets:
        for row_id, values in rows:
            entry = base_by_id.setdefault(row_id, {})
            for lang, val in values.items():
                if val != "" or lang not in entry:
                    entry[lang] = val

    all_languages: list[str] = []
    seen_langs: set[str] = set()
    for _, langs, _ in merged_sheets:
        for lang in langs:
            if lang not in seen_langs:
                seen_langs.add(lang)
                all_languages.append(lang)

    delta_sheets: list[tuple[str, list[tuple[str, dict[str, str]]]]] = []
    for sheet_name, _, rows in merged_sheets:
        kept: list[tuple[str, dict[str, str]]] = []
        for row_id, values in rows:
            if row_id not in base_by_id:
                kept.append((row_id, dict(values)))
            else:
                base_vals = base_by_id[row_id]
                diff_vals = {
                    lang: val for lang, val in values.items()
                    if val != "" and base_vals.get(lang, "") != val
                }
                if diff_vals:
                    kept.append((row_id, diff_vals))
        if kept:
            delta_sheets.append((sheet_name, kept))

    if not delta_sheets:
        first_name = merged_sheets[0][0]
        delta_sheets.append((first_name, []))
    write_structured(destination, all_languages, delta_sheets)
