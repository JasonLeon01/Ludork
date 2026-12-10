using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text.Json.Nodes;
using System.Threading;

namespace Ludork.Services;

internal sealed class GeneralDataExport
{
    private static readonly string[] sections = ["General", "Animations", "Particles"];

    internal SortedDictionary<string, string> Inputs { get; } = new(StringComparer.Ordinal);
    internal IReadOnlyDictionary<string, JsonObject> General { get; }
    internal ProjectEnumCatalog Catalog { get; }
    internal string[] OutputPaths { get; }
    internal string[] ObsoletePaths { get; }

    internal GeneralDataExport(string projectPath, GeneralEnumService generator, CancellationToken token)
    {
        Dictionary<string, EditorDocumentCollection> collections = ProjectDataStore.CreateDocumentSections();
        List<(string Section, string Root, string Path)> files = [];
        foreach (string section in sections)
        {
            string root = Path.Combine(projectPath, "Data", section);
            if (!EditorPathSandbox.TryResolve(projectPath, root, out _, allowMissing: true))
                throw new InvalidDataException("Invalid General Data export directory: " + root);
            if (Directory.Exists(root))
                collect(section, root, root);
        }
        (string Key, JsonObject Data, string Hash)[] contents = EditorValidationBatch.RunFiles(files, input =>
        {
            byte[] content = File.ReadAllBytes(input.Path);
            string key = Path.ChangeExtension(Path.GetRelativePath(input.Root, input.Path), null)!.Replace('\\', '/');
            (_, JsonObject? data, string? error) = ProjectDataStore.ParseSectionFile(
                input.Section, key, collections[input.Section], content);
            if (data is null)
                throw new InvalidDataException(input.Path + ": " + (string.IsNullOrEmpty(error) ? "Invalid project data" : error));
            return (key, data, Convert.ToHexStringLower(SHA256.HashData(content)));
        }, token);
        for (int index = 0; index < files.Count; index++)
        {
            (string key, JsonObject data, string hash) = contents[index];
            collections[files[index].Section].Add(key, data);
            Inputs.Add(relative(files[index].Path), hash);
        }
        General = collections["General"];
        Catalog = new ProjectEnumCatalog(General, collections["Animations"].Keys, collections["Particles"].Keys);
        string[] expected = generator.GetOutputPaths(Catalog);
        ObsoletePaths = generator.GetObsoletePaths(expected, token);
        OutputPaths = expected.Concat(ObsoletePaths).Select(relative).Distinct(StringComparer.OrdinalIgnoreCase).ToArray();

        string relative(string path) => Path.GetRelativePath(projectPath, path).Replace('\\', '/');

        void collect(string section, string root, string directory)
        {
            token.ThrowIfCancellationRequested();
            foreach (string entry in Directory.EnumerateFileSystemEntries(directory))
            {
                if (EditorPathSandbox.IsLink(entry))
                    throw new InvalidDataException("General Data export paths must not contain symbolic links: " + entry);
                if (Directory.Exists(entry))
                    collect(section, root, entry);
                else if (Path.GetExtension(entry).Equals(".json", StringComparison.OrdinalIgnoreCase)
                    && !DataConfig.isAnimationCache(entry))
                    files.Add((section, root, entry));
            }
        }
    }
}
