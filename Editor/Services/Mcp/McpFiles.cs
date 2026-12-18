using Ludork.Models;
using Ludork.ViewModels;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static partial class McpFiles
{
    internal static IEnumerable<McpTool> Tools()
    {
        (string, JsonObject, bool) path = ("path", McpSchema.String(
            "Exact project-relative file path under Assets/ or managed Data/, including the extension. Use / separators."), true);
        (string, JsonObject, bool) destination = ("destination", McpSchema.String(
            "New project-relative file path in the same resource category, including the unchanged extension."), true);
        yield return new McpTool("file_references", "List incoming and outgoing references known to the editor for one file.",
            McpAccess.Read, McpSchema.Object(path, ("offset", McpSchema.Integer("Zero-based start, default 0."), false),
                ("limit", McpSchema.Integer("Page size from 1 to 200, default 50."), false)), referencesAsync);
        yield return new McpTool("file_create_directory", "Create one missing folder under an existing Assets folder on disk.",
            McpAccess.Edit, McpSchema.Object(("path", McpSchema.String("Project-relative folder, e.g. Assets/Icons."), true)),
            createDirectoryAsync);
        yield return new McpTool("file_import", "Copy an image, font, audio or video file from an authorised import root into Assets on disk. No overwrite.",
            McpAccess.Edit, McpSchema.Object(("source", McpSchema.String("Absolute file path inside an --import-root directory."), true),
                path), importAsync);
        yield return new McpTool("file_copy", "Copy one media asset on disk or create an unsaved copy of a managed resource.",
            McpAccess.Edit, McpSchema.Object(path, destination),
            (context, args, token) => transferAsync(context, args, token, true));
        yield return new McpTool("file_move", "Stage a file move and update recognised references. Save to commit.",
            McpAccess.Edit, McpSchema.Object(path, destination), moveAsync);
        yield return new McpTool("file_rename", "Stage a file rename and update recognised references. Save to commit.",
            McpAccess.Edit, McpSchema.Object(path, ("name", McpSchema.String("New filename with unchanged extension, no directory."), true)),
            moveAsync);
        yield return new McpTool("file_delete_preview", "Check current and saved references and preview one deletion. Returns a single-use confirmation.",
            McpAccess.Delete, McpSchema.Object(path), (context, args, token) =>
                PreviewDeletionAsync(context, args, token, "file_delete", args["path"]!.GetValue<string>()), Preview: true);
        yield return new McpTool("file_delete", "Delete the previewed file now, discarding unsaved edits. Saved files go to Trash. Editor undo is unavailable.",
            McpAccess.Delete, McpSchema.Object(path, ("confirmation", McpSchema.String("Token from file_delete_preview on this connection."), true)),
            (context, args, token) => DeleteAsync(context, args, token, "file_delete"));
    }

    private static async Task<object> referencesAsync(McpContext context, JsonObject args, CancellationToken token)
    {
        int offset = args["offset"]?.GetValue<int>() ?? 0;
        int limit = args["limit"]?.GetValue<int>() ?? 50;
        if (offset < 0 || limit is < 1 or > 200)
            throw new McpException("invalid_arguments", "Expected a non-negative offset and a limit from 1 to 200.");
        string path = args["path"]!.GetValue<string>();
        string file = resolveFile(context.Data, path, existing: true);
        ReferenceIndexSnapshot snapshot = (await context.Session.ReferenceIndex.GetCurrentAsync(null)).Snapshot;
        token.ThrowIfCancellationRequested();
        HashSet<string> ids = snapshot.Nodes.Where(node => snapshot.GetNodePath(node.Id) == file)
            .Select(node => node.Id).ToHashSet(StringComparer.Ordinal);
        ReferenceRecord[] records = snapshot.References.Where(record => ids.Contains(record.Target) || ids.Contains(record.Source)).ToArray();
        string? location(string id)
        {
            string fullPath = snapshot.GetNodePath(id);
            return fullPath.Length != 0 && EditorPathSandbox.IsSameOrChildPath(context.Data.ProjectPath, fullPath)
                ? relative(context.Data, fullPath) : null;
        }
        return new
        {
            path, offset, total = records.Length,
            references = records.Skip(offset).Take(limit).Select(record => new
            {
                direction = ids.Contains(record.Source) ? "outgoing" : "incoming",
                source = record.Source, sourcePath = location(record.Source),
                target = record.Target, targetPath = location(record.Target),
                kind = record.Kind, field = record.Path
            }).ToArray()
        };
    }

    private static Task<object> createDirectoryAsync(McpContext context, JsonObject args, CancellationToken token)
    {
        string path = args["path"]!.GetValue<string>();
        string directory = resolveProjectPath(context.Data, path);
        if (!path.StartsWith("Assets/", StringComparison.Ordinal)
            || !GameAssetPath.TryGetDirectoryRelativePath("/Game/" + path, out _))
            throw new McpException("invalid_path", "Choose an Assets subdirectory.");
        requireNewDestination(context.Data, directory);
        token.ThrowIfCancellationRequested();
        FileOperationResult result = explorer(context).CreateDirectoryAt(Path.GetFileName(directory), Path.GetDirectoryName(directory));
        return Task.FromResult(completed(result, path, false));
    }

    private static async Task<object> importAsync(McpContext context, JsonObject args, CancellationToken token)
    {
        string source = args["source"]!.GetValue<string>();
        string path = args["path"]!.GetValue<string>();
        if (!Path.IsPathFullyQualified(source) || source.Split(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)
            .Any(part => part is "." or "..") || !context.ImportRoots.Any(root =>
            EditorPathSandbox.TryResolve(root, source, out string file)
            && Path.GetFullPath(source) == file && File.Exists(file)
            && Path.GetRelativePath(root, file).Split(Path.DirectorySeparatorChar).All(ValidSegment)))
            throw new McpException("import_denied", "Select a file under an authorised --import-root without links.");
        string target = resolveFile(context.Data, path, existing: false);
        if (!path.StartsWith("Assets/", StringComparison.Ordinal) || !sameExtension(source, target))
            throw new McpException("invalid_path", "Import into Assets with the original media extension.");
        return completed(await explorer(context).ImportAssetAsync(source, target, token), path, false);
    }

    private static Task<object> moveAsync(McpContext context, JsonObject args, CancellationToken token)
        => transferAsync(context, args, token, false);

    private static async Task<object> transferAsync(McpContext context, JsonObject args, CancellationToken token, bool copy)
    {
        string path = args["path"]!.GetValue<string>();
        string source = resolveFile(context.Data, path, existing: true);
        string destination;
        if (args["name"]?.GetValue<string>() is string name)
        {
            if (!ValidSegment(name))
                throw new McpException("invalid_path", "A rename requires a single filename.");
            destination = path[..(path.LastIndexOf('/') + 1)] + name;
        }
        else
            destination = args["destination"]!.GetValue<string>();
        string target = resolveFile(context.Data, destination, existing: false);
        bool asset = path.StartsWith("Assets/", StringComparison.Ordinal);
        if (asset != destination.StartsWith("Assets/", StringComparison.Ordinal) || !sameExtension(source, target)
            || !context.Data.Worlds.MapPathPolicy.CanTransferPath(source, target))
            throw new McpException("invalid_path", "Keep the file in its original category and retain the extension.");
        if (!copy)
            checkFixedPath(context.Data, source);
        token.ThrowIfCancellationRequested();
        FileOperationResult result = copy && asset
            ? await explorer(context).ImportAssetAsync(source, target, token)
            : await explorer(context).TransferResourceAsync(source, target, copy);
        return completed(result, destination, !copy || !asset);
    }

    private static FileExplorerViewModel explorer(McpContext context) => context.Session.FileExplorers.ActiveTab.Explorer;

    private static object completed(FileOperationResult result, string path, bool requiresSave)
    {
        if (!result.Changed)
            throw new McpException("file_operation_failed", result.Errors.Count == 0
                ? "The editor refused the file operation." : string.Join(Environment.NewLine, result.Errors));
        return new { path, requiresSave, warnings = result.Errors };
    }
}
