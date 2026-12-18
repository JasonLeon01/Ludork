# Build, export, play and diagnose

> Verify [feature] by [reproduction steps]. Observe [expected result], collect relevant diagnostics, and stop the test game when finished.

1. Call `ludork_project_status` and `ludork_project_validate`. Inspect the entire `ludork_project_changes` result. If saving is authorised, pass its current `revision` to `ludork_project_save`. A global save includes work in other editor windows for this project. On `save_required` or a version conflict, review the changes again.
2. Use `ludork_project_start` with one `operation` at a time. Choose `construct` for the first C++ Source build or changed native inputs. Standalone skips this step. Choose `export` for the first export and whenever saved inputs require it. Choose `play` after the required steps succeed.
3. Check `ludork_task_status` with the returned `taskId` for progress, connection readiness and outcome. Read `ludork_task_logs` incrementally by passing `nextCursor` as the next `cursor`. Capture the first actionable error before starting another task, as only the latest task is retained. A task ID confirms acceptance only. On failure, examine the named resource, node or compiler input before retrying.
4. Exercise the requested behaviour if interaction is available. For plug-in tasks, use a connection authorised for the same plug-in and check the completed task's `output`. Use `ludork_task_cancel` for the specific running test or preparation task and confirm its final state. Keep unrelated sessions intact.
5. Report the operations that actually completed, observed results, useful log excerpts and any unverified steps. Omit credentials and private paths.
