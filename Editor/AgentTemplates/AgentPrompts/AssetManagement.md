# Manage assets and references

> [Import, copy, rename, move or delete] [file] at [destination]. Preserve valid references and report anything that must be updated by hand.

1. Inspect the current paths with `ludork_asset_list` and `ludork_project_changes`. Check `ludork_file_references` for each affected file and `ludork_source_search` for hard-coded paths. File tools use paths relative to the project, including extensions. Asset references inside resources use `/Game/Assets/...`.
2. To import media, pass an absolute `source` under an authorised import root and a project-relative `path` to `ludork_file_import`. Use `ludork_file_create_directory` for a missing Assets subfolder. Check the destination first. Imports write to disk immediately.
3. For a copy or move, use `ludork_file_copy` or `ludork_file_move` with `path` and `destination`, including filenames. For `ludork_file_rename`, pass the new filename as `name`. Preserve the extension. Media copies take effect immediately. Managed copies and path changes require global Save. Verify updated references before saving.
4. For an authorised deletion, call `ludork_file_delete_preview` or the chosen plug-in tool's own `_preview`. Inspect current and saved references, affected paths and unsaved edits. Resolve referring resources and save them first. If blocked, stop and report the precise blocker.
5. Deleting a resource is immediate and cannot be undone in the editor. Trash holds the last saved copy. A never-saved file has no recoverable copy. Only proceed for the approved target using the matching deletion tool (`ludork_file_delete` for the built-in preview) with the same arguments, revision and single-use `confirmation` on the same connection. Repeat the preview if anything changes.
6. Verify the final paths, reference tree and remaining changes. Report manual fixes needed for dynamic or handwritten references.
