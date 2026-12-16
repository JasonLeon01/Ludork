---
name: ludork-mcp
description: Maintain Ludork's local MCP server, editor automation, project AI instructions, task prompts and optional Codex and Claude Code setup.
---

# Ludork MCP

## Trace the operation

Read the [repository rules](../../../AGENTS.md#mcp-and-project-agent-guides). In the documentation worktree start at `documents/trunk/docs/en_GB/Editor User Guide/Connecting AI tools with MCP.md`. Read the affected resource or project workflow page. Follow that domain's skill for authoring and generated content.

- [Program.cs](../../../Program.cs) handles the stdio entry before desktop startup. [McpHost](../../../Editor/Services/Mcp/McpHost.cs) serves the SDK and enforces the configured project and permissions. [McpDesktop](../../../Editor/Services/Mcp/McpDesktop.cs) accepts local, current-user pipe connections. Keep stdout exclusively for MCP. Never forward arbitrary process arguments, paths or console commands.
- [McpRegistry](../../../Editor/Services/Mcp/McpRegistry.cs) composes the tool catalogue. Define a tool once in its domain, with its name without the prefix, purpose, explicit JSON input schema, access level and handler. Test both discovery and denied direct calls. Ensure resource sections and operation names match the editor and that their handlers implement what they advertise.
- [McpContext](../../../Editor/Services/Mcp/McpContext.cs) binds the current project window and coordinates edit locks, revision checks and pending inputs. Use existing services and snapshot validation. Keep UI state on the UI thread and use the project's batch helpers for independent reads. Verify user edits made between read and write are retained.
- Keep explicit save dependent on the full change list reviewed on that connection. Preserve deletion preview, reference checks and single-use confirmation. Report stale input or closed sessions. Never replay mutations on reconnect. Keep long operations observable and cancellable after the tool returns.
- For new paths check confinement, links, fixed directories and generated outputs. Never include secrets, raw commands, private settings or unrestricted file reads in responses.

## Maintain the user workflow

Update the affected [English project templates](../../../Editor/AgentTemplates/) and task guidance. Keep the main guide short and link the relevant prompts. Preserve the relative Claude link and default read-only settings. Never write into an existing project or the user's global client configuration on editor startup. Check the final project path in both clients and keep machine-specific files out of version control and distribution packages.

## Verify

Follow [ludork-verify](../ludork-verify/SKILL.md) and run the [compiled MCP checks](../../../tools/README.md#local-mcp-server). In a disposable project check the matching UI operation and a real tool call. For changes involving writes use a second client, confirm unsaved visibility, stale revision rejection and undo where supported, then save explicitly and reopen. For runtime tools test progress, logs, errors and stop. Verify default-off and enabled installation for changes to New Project. Update every affected documentation locale.
