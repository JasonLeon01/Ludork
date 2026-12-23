# Game Localisation Workflow

Author runtime game strings in `Data/Locale/Locale.xlsx` and editor-only Blueprint, material and configuration labels in `Data/Locale/NodeLocale.xlsx` and `Data/Locale/LabelLocale.xlsx`, using Official Locale Tools to export Lua runtime catalogues and JSON editor catalogues.

## Workflow

Ensure your project contains `Scripts/Source/Locale/Core.lua` and normal locale initialisation in `Scripts/Entry.lua`, and use a spreadsheet application that preserves cached formula values if your workbooks use formulas.

1. Install Official Locale Tools via [Official release plug-ins](<../Installing and Managing Plug-ins.md#official-release-plug-ins>).
2. Enter runtime game strings in `Data/Locale/Locale.xlsx`, node and category names in `Data/Locale/NodeLocale.xlsx`, and field, port and option labels in `Data/Locale/LabelLocale.xlsx`.
3. Select **Export** to refresh editor labels, and always run it before launching or packaging the project.
4. Format runtime strings in scripts and data with `LOC("ID")` or `{ID}`.

## Workbooks

All three workbooks under `Data/Locale/` share the same worksheet structure rules:

| Workbook | Key (`ID`) | Purpose |
|---|---|---|
| `Data/Locale/Locale.xlsx` | Arbitrary runtime string ID (such as `TITLE_START`) | In-game text and `{ID}` editor hints |
| `Data/Locale/NodeLocale.xlsx` | Blueprint members, material node types and categories (such as `AddItem` or `TextureUV`) | Editor node titles and picker entries |
| `Data/Locale/LabelLocale.xlsx` | Blueprint variables, material parameter IDs, port names and Boolean option labels (such as `playerHp`, `reflectUpwards`, `ReflectionUpwards` or `Top to Bottom`) | Editor display labels only (keys and stored values remain unchanged) |

To translate a **System Config** (`F4`) field, add `Configs/<path>.<field>` to `LabelLocale.xlsx`, where `<path>` is relative to `Data/Configs` without `.json`. For example, `Configs/System.title` translates the game title field without affecting other labels named `title`; missing entries fall back to the raw field name.

- **Headers:** Every worksheet uses row 1 as its header row. Column A must be `ID` (case-insensitive), and columns B onwards name target languages such as `en_GB` and `zh_CN`. The plug-in trims surrounding whitespace from language headers and ignores blank headers; every worksheet requires at least one language column.
- **Rows and merging:** Rows with a blank ID are skipped. IDs are trimmed and case-sensitive. Multiple worksheets within a workbook merge into that workbook's catalogue: duplicate IDs are reported with both the first and duplicate cell coordinates, and a non-empty later value overwrites the earlier value for that language.
- **Formulas and leading equals signs:** Formula cells export their cached value when present; without a cached value, the exported text is the formula minus its leading `=`. Enter `'=` or `'==` to export a literal `=` or `==`.
- **Game-template merging:** When creating a project from a gameplay template (such as Magic Tower), Official Locale Tools merges matching `Data/Locale/*.xlsx` workbooks across the Empty base and the gameplay template via `RegisterTemplateMergeHook`, taking the union of language columns, overriding matching IDs with the gameplay template's non-empty values and appending new IDs so gameplay templates only store incremental locale rows.

## Export

During unified editor **Export**, Official Locale Tools exports `Locale.xlsx` to one UTF-8 Lua table per language at `Scripts/Source/Locale/<language>.lua`:

```lua
return {
    ["TITLE_START"] = "Start",
    ["TITLE_EXIT"] = "Exit",
}
```

It also exports `NodeLocale.xlsx` and `LabelLocale.xlsx` to UTF-8 JSON objects sorted by key at `Data/Locale/NodeLocale/<language>.json` and `Data/Locale/LabelLocale/<language>.json`:

```json
{
  "AddItem": "Add Item"
}
```

- **Validation:** Each language name must be a single non-empty filename without leading or trailing whitespace, a trailing dot, control characters, path separators or invalid filename characters, and cannot be a [Windows reserved device name](<../../Getting Started/Project Templates.md#template-reference>). Lua output also reserves `Core`. Before writing any catalogues, Export stops if a workbook is malformed or if two output filenames in the same workbook differ only in case, such as `en_gb` and `en_GB`.
- **Obsolete files:** A missing workbook skips its export without error. Removing `Locale.xlsx` leaves existing Lua files in place; when the workbook is present, cleanup deletes only obsolete Lua tables bearing the generator marker and preserves `Core.lua`. Removing an editor workbook deletes the JSON files in its dedicated output directory and removes that directory once empty.
- **Recovery:** Each workbook commits separately. If export fails or is cancelled before a workbook finishes, the plug-in rolls back that workbook's creations, replacements, case changes and deletions while earlier committed workbooks stay updated. When rollback succeeds after cancellation but temporary files cannot be removed, Export still finishes as cancelled and logs a cleanup warning. If recovery fails, the error reports any retained backup paths; a cleanup failure after commit leaves the new files in place.
- **Encoding:** Export preserves Unicode text as UTF-8, escaping Lua string literals for `Scripts/Source/Locale/*.lua` and writing unescaped Unicode JSON strings for `Data/Locale/{NodeLocale,LabelLocale}/*.json`.
- **Change detection and packaging:** All three workbooks and their generated files participate in [Export change detection](<../../Editor User Guide/Run Debug and Package.md#construct-export-and-play>). Run **Export** before running or packaging the game from the command line. [Game packages](<../../Editor User Guide/Run Debug and Package.md#packaged-and-excluded-files>) use the exported language modules in `Scripts/Source/Locale/`, while [Standalone conversion](<../../Editor User Guide/Run Debug and Package.md#convert-source-to-a-standalone-project>) also retains `Data/Locale/` and all generated catalogues.
- **Templates and version control:** Editable project templates retain the `*.xlsx` workbooks directly under `Data/Locale/` and the handwritten `Core.lua`. Other contents of `Data/Locale/` and generated `Scripts/Source/Locale/*.lua` files are git-ignored and omitted from templates.

## Editor hints and Blueprint labels

- **Field `{ID}` hints:** Any editor field whose trimmed text is a single `{TITLE_START}` token can display a live hint read from `Scripts/Source/Locale/<EditorLanguage>.lua` (falling back to `en_GB.lua`). Spaces or nested braces invalidate the token.
- **Blueprint nodes and labels:** When `Data/Locale/NodeLocale.xlsx` or `Data/Locale/LabelLocale.xlsx` is present in the project, Official Locale Tools replaces default English identifier spacing for that category using the exported JSON for `EditorLanguage`, falling back to `en_GB`, then to any explicit node `Meta.DisplayName` (such as operator symbols `+`), and finally to the raw identifier key without auto-spacing. Blueprint node headers and node-picker titles display the resolved text directly (and node-picker search matches both localised and raw names); Blueprint variable labels display the resolved text and remain clickable to reveal the raw variable name for five seconds whenever the two differ. Projects without the corresponding workbook keep standard English identifier spacing.

## Runtime

`Scripts/Entry.lua` calls `Source.Locale.Core.Init()` to load language catalogues before reading the active language via `Source.Configs.Main.LoadOrCreate()` (requiring `Core` alone does not load catalogues). Bind a local `LOC` formatter in gameplay modules:

```lua
local Locale = require("Source.Locale.Core")

local LOC = Locale.ApplyStringLocaleFormat

local buttonText = LOC("TITLE_START")
local tabLabels = Locale.ApplyListLocaleFormat({ "MENU_LOAD", "MENU_SAVE" })
local message = LOC(
    "{ITEM_NEW}: {ITEM_NAME}"
)
```

- **String formatting (`ApplyStringLocaleFormat`):** Resolves either a bare key or every `{ID}` placeholder in a string. Missing keys stay unchanged, unavailable languages fall back to `en_GB` where available, and doubled `{{` / `}}` produce literal braces. General Data strings are not auto-translated — pass them through `LOC` when displaying them.
- **List formatting (`ApplyListLocaleFormat`):** `Locale.ApplyListLocaleFormat(values: string[]): string[]` formats each element in order and returns a new array without mutating the input. Use it for tab labels and option lists, and call it again on language change.
- **Language switching:** `Locale.SetLanguage` switches the active language and synchronously broadcasts `LocaleChanged`, and the Config window persists the selection. Subscribed UI refreshes text from its original locale keys without resetting selection, focus or an active dialogue.
- **Initial language and packaging:** A new game configuration selects the platform language if it exactly matches an available catalogue, otherwise `en_GB`, while preserving existing saved settings; see [Runtime configuration](<../../Lua and Blueprint Scripting/Default Gameplay/Runtime Data Configuration and Saves.md#configuration>). Lua compilation and **Archive Assets, Data and Scripts (.ldpak)** process `Core.lua` and generated language tables along with the rest of `Scripts`.
- **Reloading:** Restart the game after exporting updated translations. [Lua hot reload](<../../Lua and Blueprint Scripting/Lua Runtime and Modules.md#lua-hot-reload>) preserves already-loaded language tables.

> **Note:** Workbooks and generated JSON under `Data/Locale/` are project authoring and editor-only resources rather than runtime databases or save formats. Plug-in UI localisation is independent of project localisation catalogues.
