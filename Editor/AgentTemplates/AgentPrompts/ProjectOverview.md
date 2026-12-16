# Inspect a project

> Explain how [feature] works in this game. Trace it from [entry point] to [observable result]. Identify the resources I would change and flag any unsaved work. Leave the project unchanged.

1. Check `ludork_capabilities`, `ludork_project_status` and `ludork_project_changes`. Distinguish a Standalone project from a C++ Source project and report any active operation.
2. Use `ludork_resource_list` to find the starting resource. Read it with `ludork_resource_read` and follow incoming and outgoing references with `ludork_file_references`.
3. Look up Lua and native signatures with `ludork_api_search`. Search for concrete callers with `ludork_source_search`, including references assembled in code. Check engine behaviour with `ludork_docs_search`.
4. Verify each dependency against a live resource or a source location. Give exact resource keys and field names. If a project lacks a database, check the selected gameplay content before treating its absence as a defect. Identify missing evidence explicitly.
