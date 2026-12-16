"""Check Ludork's embedded agent templates and the stdio contract of a built editor."""

import argparse
import asyncio
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import tomllib
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
PROTOCOL = "2025-11-25"


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def check_projects(editor, root, project):
    probe = root / "Check.csproj"
    probe.write_text(
        '<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup><OutputType>Exe</OutputType>'
        '<TargetFramework>net9.0</TargetFramework></PropertyGroup></Project>', encoding="utf-8")
    shutil.copyfile(Path(__file__).with_name("McpProjectCheck.cs.template"), root / "Program.cs")
    subprocess.run(["dotnet", "run", "--project", probe, "--", editor, root, project],
                   cwd=ROOT, check=True, timeout=120)
    contract = json.loads((root / "contract.json").read_bytes())
    checkbox = next(node for node in ET.parse(ROOT / "Editor/Views/NewProjectWindow.axaml").iter()
                    if node.get("{http://schemas.microsoft.com/winfx/2006/xaml}Name") == "InstallAgentTemplatesCheckBox")
    require(checkbox.get("IsChecked") == "False", "New projects must default to AI templates off")
    default = root / "Default"
    for name in ("AGENTS.md", "CLAUDE.md", "AgentPrompts", ".mcp.json", ".codex"):
        require(not (default / name).exists() and not (default / name).is_symlink(), f"Default project added {name}")
    require((default / ".gitignore").read_text() == "/EditorCache/", "Default project modified .gitignore")

    expected = {"command": str(editor), "args": ["--mcp", "--project", str(project / "Main.proj")]}
    codex = tomllib.loads((project / ".codex/config.toml").read_text(encoding="utf-8"))
    claude = json.loads((project / ".mcp.json").read_bytes())
    require(codex == {"mcp_servers": {"ludork": expected}}, "Incorrect project-level Codex configuration")
    require(claude == {"mcpServers": {"ludork": {"type": "stdio", **expected}}},
            "Incorrect project-level Claude Code configuration")
    ignore = (project / ".gitignore").read_text(encoding="utf-8").splitlines()
    require({"/EditorCache/", "/.codex/config.toml", "/.mcp.json"} <= set(ignore), "Incorrect .gitignore")
    link = project / "CLAUDE.md"
    if contract["missingLink"]:
        require(not link.exists() and not link.is_symlink(), "Failed link must not leave a copied file")
        try:
            (project / "test-link").symlink_to("AGENTS.md")
        except OSError:
            print("Checked the symbolic link warning on a restricted file system")
        else:
            raise ValueError("CLAUDE.md was not installed but this file system supports symbolic links")
    else:
        require(link.is_symlink() and link.readlink() == Path("AGENTS.md") and link.samefile(project / "AGENTS.md"),
                "CLAUDE.md must link to AGENTS.md in the project root")
    return contract


def check_prompts(project, tools):
    source = ROOT / "Editor/AgentTemplates"
    prompts = sorted((source / "AgentPrompts").glob("*.md"))
    require(len(prompts) >= 9, "Missing built-in task prompts")
    index = project / "AGENTS.md"
    require(index.read_bytes() == (source / "AGENTS.md.template").read_bytes(), "Outdated AGENTS.md")
    for prompt in prompts:
        relative = prompt.relative_to(source)
        require((project / relative).read_bytes() == prompt.read_bytes(), f"Outdated {relative}")
        require(f"]({relative.as_posix()})" in index.read_text(encoding="utf-8"), f"Unlisted {relative}")
    for file in [index, *(project / "AgentPrompts").glob("*.md")]:
        text = file.read_text(encoding="utf-8")
        for target in re.findall(r"\]\(([^)]+)\)", text):
            if not target.startswith(("https://", "#")):
                link = (file.parent / target.split("#")[0]).resolve()
                require(link.is_relative_to(project) and link.is_file(), f"{file.name}: invalid link {target}")
        missing = set(re.findall(r"\bludork_[a-z0-9_]+\b", text)) - tools.keys()
        require(not missing, f"{file.name}: unknown tools {missing}")


def validate_schema(schema, name):
    kind = schema.get("type")
    require(kind in {"boolean", "string", "object", "integer", "number", "array"}, f"{name}: missing type")
    if kind == "array":
        validate_schema(schema["items"], name + "[]")
    if "properties" in schema:
        required = schema.get("required", [])
        require(set(required) <= schema["properties"].keys() and len(set(required)) == len(required),
                f"{name}: invalid required parameters")
        for field, spec in schema["properties"].items():
            validate_schema(spec, f"{name}.{field}")


def check_catalogue(tools, capabilities, contract, permissions):
    entries = {tool["name"]: tool for tool in tools}
    access = capabilities["tools"]
    require(len(entries) == len(tools) and entries.keys() == access.keys(), "Duplicate or missing MCP tools")
    require(set(capabilities["permissions"]) == permissions, "Incorrect permission set")
    for key in ("sections", "operations"):
        values = capabilities[key]
        require(sorted(values) == sorted(contract[key]), f"Unexpected {key}: {values} vs {contract[key]}")
    for name, tool in entries.items():
        require(re.fullmatch(r"ludork_[a-z][a-z0-9_]*", name) and tool["description"].strip(), f"Invalid tool {name}")
        require(access[name] in permissions, f"{name}: permission leak")
        require(tool["annotations"]["readOnlyHint"] == (access[name] == "read"), f"{name}: incorrect read-only hint")
        schema = tool["inputSchema"]
        require(schema["type"] == "object" and schema.get("additionalProperties") is False, f"{name}: open input")
        validate_schema(schema, name)
        if access[name] in {"edit", "delete"}:
            require("revision" in schema["required"], f"{name}: missing revision check")
    for tool in ("resource_list", "resource_read", "resource_validate", "resource_edit", "resource_create", "project_start"):
        name = "ludork_" + tool
        if name in entries:
            field, key = ("operation", "operations") if tool == "project_start" else ("section", "sections")
            choices = entries[name]["inputSchema"]["properties"][field]["enum"]
            require(sorted(choices) == sorted(contract[key]), f"{name}: incomplete {key}")
    return access


async def exercise(editor, project, contract, permissions):
    command = [editor, "--mcp", "--project", project / "Main.proj"]
    if permissions:
        command.extend(["--allow", ",".join(permissions)])
    process = await asyncio.create_subprocess_exec(*command, stdin=asyncio.subprocess.PIPE,
                                                   stdout=asyncio.subprocess.PIPE, limit=2**20)

    async def send(method, params, request_id=None):
        message = {"jsonrpc": "2.0", "method": method, "params": params}
        if request_id is not None:
            message["id"] = request_id
        process.stdin.write(json.dumps(message).encode() + b"\n")
        await process.stdin.drain()
        if request_id is None:
            return
        line = await asyncio.wait_for(process.stdout.readline(), 30)
        require(line, f"Editor exited before replying to {method}")
        response = json.loads(line)
        require(response.get("id") == request_id and "result" in response, f"Invalid {method} reply: {response}")
        return response["result"]

    try:
        server = await send("initialize", {"protocolVersion": PROTOCOL, "capabilities": {},
                                           "clientInfo": {"name": "LudorkCheck", "version": "1"}}, 1)
        require(server["protocolVersion"] == PROTOCOL and "tools" in server["capabilities"], "Invalid handshake")
        await send("notifications/initialized", {})
        tools = (await send("tools/list", {}, 2))["tools"]
        call = {"name": "ludork_capabilities", "arguments": {}}
        result = await send("tools/call", call, 3)
        capabilities = result["structuredContent"]
        require(not result.get("isError") and capabilities["version"] == server["serverInfo"]["version"]
                and capabilities["project"] == str(project / "Main.proj"), "Invalid session identity")
        access = check_catalogue(tools, capabilities, contract, {"read", *permissions})
        bad = await send("tools/call", {**call, "arguments": {"project": "elsewhere"}}, 4)
        require(bad.get("isError") and bad["structuredContent"]["error"] == "invalid_arguments",
                "Unexpected project override accepted")
        if "delete" not in permissions:
            name = "ludork_file_delete" if permissions else "ludork_project_save"
            bad = await send("tools/call", {"name": name, "arguments": {}}, 5)
            require(bad.get("isError") and bad["structuredContent"]["error"] == "permission_denied",
                    f"Missing permission check for {name}")
        process.stdin.close()
        require(await asyncio.wait_for(process.wait(), 10) == 0, "MCP process failed on EOF")
        return access
    finally:
        if process.returncode is None:
            process.kill()
            await process.wait()


async def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("editor", type=Path)
    editor = parser.parse_args().editor.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="Ludork MCP ") as temporary:
        root = Path(temporary).resolve()
        project = root / "测试 project 🚀"
        contract = check_projects(editor, root, project)
        full = await exercise(editor, project, contract, ["edit", "run", "delete"])
        for permissions in ([], ["edit"]):
            subset = await exercise(editor, project, contract, permissions)
            expected = {name: access for name, access in full.items() if access in {"read", *permissions}}
            require(subset == expected, f"Wrong tools for {permissions}")
        for name, access in (("project_status", "read"), ("project_save", "edit"), ("file_delete_preview", "delete"),
                             ("file_delete", "delete"), ("project_start", "run"), ("task_cancel", "run")):
            require(full["ludork_" + name] == access, f"Wrong permission for {name}")
        check_prompts(project, full)
        print(f"Verified {len(full)} Ludork MCP tools, project templates and client configurations")


if __name__ == "__main__":
    asyncio.run(main())
