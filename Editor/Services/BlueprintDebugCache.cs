using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace Ludork.Services;

internal sealed class BlueprintDebugCache
{
    internal const string RelativePath = ProjectToolConstants.EditorCacheDirectory + "/BlueprintDebug.json";
    private readonly string projectPath;
    private readonly string? originalHash;

    internal sealed record Program(string Source, string Hash)
    {
        internal static Program Create(string source, string lua, string meta) =>
            new(source, Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(lua + "\0" + meta))));
    }

    internal Dictionary<string, Program> Programs { get; }

    internal BlueprintDebugCache(string projectPath, string? expectedHash)
    {
        this.projectPath = projectPath;
        string path = resolve(projectPath);
        byte[]? content = File.Exists(path) ? File.ReadAllBytes(path) : null;
        originalHash = content is null ? null : Convert.ToHexStringLower(SHA256.HashData(content));
        Programs = content is not null && originalHash == expectedHash
            ? JsonSerializer.Deserialize<Dictionary<string, Program>>(content)
                ?? throw new InvalidDataException("Invalid Blueprint debug cache.")
            : new Dictionary<string, Program>(StringComparer.Ordinal);
    }

    internal string Stage(IEnumerable<string> graphs, EditorFileSaveBatch batch)
    {
        SortedDictionary<string, Program> active = new(StringComparer.Ordinal);
        foreach (string graph in graphs)
            active.Add(graph, Programs[graph]);
        byte[] content = JsonSerializer.SerializeToUtf8Bytes(active, EmbeddedContent.WriteOptions);
        string hash = Convert.ToHexStringLower(SHA256.HashData(content));
        if (hash != originalHash)
            batch.Write(resolve(projectPath), content);
        return hash;
    }

    internal static bool IsCurrent(string projectPath, string? expectedHash) =>
        expectedHash is not null && fingerprint(projectPath) == expectedHash;

    internal bool CanWrite() => fingerprint(projectPath) == originalHash;

    private static string? fingerprint(string projectPath) =>
        ProjectDiskSnapshot.ReadFingerprint(resolve(projectPath))?.ToLowerInvariant();

    private static string resolve(string projectPath)
    {
        if (!EditorPathSandbox.TryResolve(projectPath, RelativePath, out string path, allowMissing: true)
            || Directory.Exists(path))
            throw new InvalidDataException("Invalid Blueprint debug cache path: " + RelativePath);
        return path;
    }
}
