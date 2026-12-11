# Official Locale Tools

`Plugins/OfficialLocaleTools` is the official plug-in for project translation workbooks and serves as the reference implementation for an ordinary menu command, a text-hint provider, a display-name provider, Export hooks and a before-Pack exclusion hook (it registers no map-item context-menu command).

Install it through [Official release plug-ins](<../Installing and Managing Plug-ins.md#official-release-plug-ins>) and confirm it reports **Loaded** in the **Plug-in Manager**.

## Registration

The entry type loads the plug-in's own `locale.json`, then registers seven components:

- A **Database** menu command (order `900`) that opens `Data/Locale/Locale.xlsx`
- `LocaleTextHintProvider` for `{ID}` editor hints
- `EditorLocaleDisplayNameProvider` via `RegisterDisplayNameProvider` for Blueprint node and variable/port labels
- `LocaleExportHook` via `RegisterBeforeExportHook` for `Data/Locale/Locale.xlsx`
- `EditorLocaleExportHook` via `RegisterBeforeExportHook` for `Data/Locale/NodeLocale.xlsx` and `Data/Locale/LabelLocale.xlsx`
- `LocaleTemplateMergeHook` via `RegisterTemplateMergeHook` to merge base and game-template `Data/Locale/*.xlsx` workbooks when creating a project
- A before-Pack hook that excludes `Data/Locale` from final game packages (skipped during Standalone project conversion so authoring workbooks and editor JSON catalogues stay intact)

`LocaleExportHook` declares `Data/Locale/Locale.xlsx` as its input and the generated Lua language files under `Scripts/Source/Locale/` as outputs, while `EditorLocaleExportHook` declares `Data/Locale/NodeLocale.xlsx` and `Data/Locale/LabelLocale.xlsx` as inputs and their generated JSON files under `Data/Locale/NodeLocale/` and `Data/Locale/LabelLocale/` as outputs. Both hooks participate in Export change detection and refresh their internal caches plus editor hints and display names after every export attempt.

See [Game Localisation Workflow](<Game Localisation Workflow.md>) for workbook rules, generated Lua and JSON files, editor display behaviour and runtime usage.

## Menu behaviour

The menu handler requires an open project, verifies that `Data/Locale/Locale.xlsx` exists and asks the operating system to open it with the default spreadsheet application, reporting handled warnings and errors through `IPluginUserInterface`.

## Plug-in and game languages

`Plugins/OfficialLocaleTools/locale.json` localises the plug-in's own menu label and diagnostic messages using `EditorLanguage`. It is completely separate from the project's game and editor localisation catalogues.
