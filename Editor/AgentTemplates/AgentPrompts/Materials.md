# Material graphs

> Give [surface or Actor] a [visual effect] material. Expose [parameter] with [default and range], keep [existing channel] unchanged and check [lighting conditions].

1. Use `ludork_resource_list` and `ludork_resource_read` to inspect an existing `Materials` graph, its rendering settings and parameter types. Check assignments with `ludork_file_references`. For a shared material, decide whether the requested effect belongs on a separate resource.
2. Check supported nodes, input types and output channels with `ludork_docs_search`. Use `ludork_resource_create` for a new graph or `ludork_file_copy` to start from a working example. Preserve node IDs, unaffected links and exposed parameter names.
3. Validate the candidate with `ludork_resource_validate` and apply it with `ludork_resource_edit`. Verify the target assignment and any per-instance parameter overrides.
4. Use [Play](BuildAndDebug.md) to exercise material generation at game initialisation. For a compile failure, inspect `ludork_task_logs` and trace the reported channel or parameter back to its graph. Fix the graph and repeat the check.
