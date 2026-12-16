using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal static class AgentTemplateInstaller
{
    private const string resourcePrefix = "Ludork.Editor.AgentTemplates.";
    private const string promptPrefix = "AgentPrompts.";

    internal static async Task<bool> InstallAsync(string stagingPath, string targetPath, string editorPath,
        CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        Assembly assembly = typeof(AgentTemplateInstaller).Assembly;
        List<(string Resource, string Output)> files =
        [
            ("AGENTS.md.template", "AGENTS.md"),
            ("CodexConfig.toml.template", ".codex/config.toml"),
            ("ClaudeMcp.json.template", ".mcp.json"),
        ];
        foreach (string resource in assembly.GetManifestResourceNames())
        {
            if (!resource.StartsWith(resourcePrefix + promptPrefix, StringComparison.Ordinal)
                || !resource.EndsWith(".md", StringComparison.Ordinal))
                continue;
            string name = resource[resourcePrefix.Length..];
            files.Add((name, Path.Combine("AgentPrompts", name[promptPrefix.Length..])));
        }

        string outputPath(string relativePath)
        {
            if (!EditorPathSandbox.TryResolve(stagingPath, relativePath, out string path, allowMissing: true))
                throw new InvalidDataException(LocaleService.Get("NEW_PROJECT_TEMPLATE_INVALID") + " " + relativePath);
            return path;
        }

        string editor = escapePath(editorPath);
        string project = escapePath(Path.Combine(targetPath, "Main.proj"));
        string link = outputPath("CLAUDE.md");
        if (Path.Exists(link))
            throw new InvalidDataException(LocaleService.Get("NEW_PROJECT_TEMPLATE_INVALID") + " CLAUDE.md");
        await EditorValidationBatch.ForEachFileAsync(files, async (file, token) =>
        {
            using Stream stream = assembly.GetManifestResourceStream(resourcePrefix + file.Resource)
                ?? throw new FileNotFoundException(LocaleService.Get("NEW_PROJECT_TEMPLATE_INVALID"), file.Resource);
            using StreamReader reader = new(stream);
            string text = await reader.ReadToEndAsync(token);
            if (file.Output is ".codex/config.toml" or ".mcp.json")
                text = Regex.Replace(text, "@LUDORK_(EDITOR|PROJECT)@", match =>
                    match.Value == "@LUDORK_EDITOR@" ? editor : project);
            string path = outputPath(file.Output);
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            await using FileStream output = new(path, FileMode.CreateNew, FileAccess.Write, FileShare.None, 4096, true);
            await output.WriteAsync(Encoding.UTF8.GetBytes(text), token);
        }, cancellationToken);
        await File.AppendAllTextAsync(outputPath(".gitignore"), "\n/.codex/config.toml\n/.mcp.json\n", cancellationToken);
        cancellationToken.ThrowIfCancellationRequested();
        try
        {
            File.CreateSymbolicLink(link, "AGENTS.md");
            return true;
        }
        catch (Exception exception) when (exception is UnauthorizedAccessException or NotSupportedException
            || exception is IOException && (exception.HResult & 0xffff) is 1 or 45 or 50 or 102 or 1314)
        {
            return false;
        }
    }

    private static string escapePath(string path)
    {
        string escaped = path.Replace("\\", "\\\\", StringComparison.Ordinal).Replace("\"", "\\\"", StringComparison.Ordinal);
        return Regex.Replace(escaped, "[\x00-\x1f\x7f]", match => $"\\u{(int)match.Value[0]:X4}");
    }
}
