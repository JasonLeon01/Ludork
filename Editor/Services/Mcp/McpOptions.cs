using Ludork.Services.Plugins;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Ludork.Services.Mcp;

internal sealed record McpOptions(string Project, string[] Allow, string[] ImportRoots, string[] AllowedPlugins)
{
    internal bool Allows(ToolDefinition tool) =>
        Allows(tool.Access) && (tool.PluginId is null || AllowedPlugins.Contains(tool.PluginId));

    internal bool Allows(McpAccess access) => access switch
    {
        McpAccess.Read => true,
        McpAccess.Edit => Allow.Contains("edit"),
        McpAccess.Delete => Allow.Contains("edit") && Allow.Contains("delete"),
        McpAccess.Run => Allow.Contains("run"),
        _ => false
    };

    internal static McpOptions Parse(string[] args)
    {
        string? project = null;
        List<string> roots = [];
        HashSet<string> permissions = new(StringComparer.Ordinal);
        HashSet<string> plugins = new(StringComparer.Ordinal);
        for (int index = 1; index < args.Length; index += 2)
        {
            if (index + 1 == args.Length)
                throw new ArgumentException("Missing value for " + args[index]);
            string value = args[index + 1];
            switch (args[index])
            {
                case "--project" when project is null:
                    project = value;
                    break;
                case "--allow":
                    foreach (string permission in value.Split(',', StringSplitOptions.TrimEntries))
                        permissions.Add(permission);
                    break;
                case "--import-root":
                    roots.Add(value);
                    break;
                case "--allow-plugin":
                    plugins.Add(value);
                    break;
                default:
                    throw new ArgumentException("Usage: Ludork --mcp --project <absolute Main.proj> [--allow edit,run,delete] [--import-root <directory>] [--allow-plugin <id>]");
            }
        }
        McpOptions options = new(project ?? string.Empty, permissions.ToArray(), roots.ToArray(), plugins.ToArray());
        options.Validate();
        return options;
    }

    internal void Validate()
    {
        if (string.IsNullOrWhiteSpace(Project) || !Path.IsPathFullyQualified(Project)
            || Path.GetFileName(Project) != "Main.proj" || !File.Exists(Project)
            || !EditorPathSandbox.TryResolve(Path.GetDirectoryName(Project)!, Project, out _))
            throw new ArgumentException("--project requires an existing absolute Main.proj path without links.");
        if (Allow is null || ImportRoots is null || Allow.Any(value => value is not ("edit" or "run" or "delete"))
            || Allow.Contains("delete") && !Allow.Contains("edit"))
            throw new ArgumentException("Allowed permissions are edit, run and delete. Delete requires edit.");
        if (AllowedPlugins is null || AllowedPlugins.Any(id => !PluginPackageInspector.IsValidIdentifier(id)))
            throw new ArgumentException("--allow-plugin requires a valid plug-in ID.");
        if (ImportRoots.Any(root => string.IsNullOrEmpty(root) || !Path.IsPathFullyQualified(root)
            || !Directory.Exists(root) || EditorPathSandbox.IsLink(root)))
            throw new ArgumentException("Each --import-root must be an absolute, existing directory without links.");
    }
}
