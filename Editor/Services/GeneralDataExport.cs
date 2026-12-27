using Ludork.Models;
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
    private static readonly string[] sections = ["General", "Animations", "Particles", "Blueprints", "CommonFunctions", "Materials"];

    internal SortedDictionary<string, string> Inputs { get; } = new(StringComparer.Ordinal);
    internal IReadOnlyDictionary<string, JsonObject> General { get; }
    internal ProjectEnumCatalog Catalog { get; }
    internal string[] OutputPaths { get; }
    internal string[] ObsoletePaths { get; }
    internal BlueprintExport Blueprints { get; }
    internal MaterialExport Materials { get; }

    internal GeneralDataExport(string projectPath, GeneralEnumService generator, PreviewRuntimeSnapshot preview, CancellationToken token)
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
        EmbeddedContent.Document[] contents = EditorValidationBatch.RunFiles(files, input =>
        {
            byte[] content = File.ReadAllBytes(input.Path);
            string key = Path.ChangeExtension(Path.GetRelativePath(input.Root, input.Path), null)!.Replace('\\', '/');
            (_, JsonObject? data, string? error) = ProjectDataStore.ParseSectionFile(
                input.Section, key, collections[input.Section], content, forExport: EmbeddedContent.IsSource(input.Section));
            if (data is null)
            {
                string detail = input.Path + ": " + (string.IsNullOrEmpty(error) ? "Invalid project data" : error);
                if (input.Section is "Blueprints" or "CommonFunctions" or "Materials")
                    throw new AssetCompilationException(detail);
                throw new InvalidDataException(detail);
            }
            return new EmbeddedContent.Document(input.Section, key, relative(input.Path), data, content);
        }, token);
        foreach (EmbeddedContent.Document file in contents)
        {
            collections[file.Section].Add(file.Key, file.Data);
            Inputs.Add(file.Path, file.Section switch
            {
                "General" => EmbeddedContent.GeneralHash(file.Data),
                "Materials" or "Blueprints" or "CommonFunctions" => EmbeddedContent.InputHash(file.Section, file.Data),
                _ => Convert.ToHexStringLower(SHA256.HashData(file.Content)),
            });
        }
        General = collections["General"];
        Catalog = new ProjectEnumCatalog(General, collections["Animations"].Keys, collections["Particles"].Keys);
        Blueprints = new BlueprintExport(projectPath, contents.Where(file => file.Section != "Materials").ToArray(),
            collections["Blueprints"], collections["Materials"]);
        Materials = new MaterialExport(projectPath, preview, contents.Where(file => file.Section == "Materials").ToArray());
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
