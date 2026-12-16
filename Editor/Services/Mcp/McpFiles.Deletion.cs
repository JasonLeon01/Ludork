using Ludork.ViewModels;
using System;
using System.IO;
using System.Security.Cryptography;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal sealed partial class McpContext
{
    internal sealed record FileDeletion(string Confirmation, string Revision, string Path, string? SavedFile,
        string? Digest, DateTimeOffset Expires);

    internal FileDeletion? PendingFileDeletion { get; set; }
}

internal static partial class McpFiles
{
    private static async Task<object> previewDeletionAsync(McpContext context, JsonObject args, CancellationToken token)
    {
        context.PendingFileDeletion = null;
        string path = args["path"]!.GetValue<string>();
        string file = resolveFile(context.Data, path, existing: true);
        string? saved = deletionTarget(context.Data, file);
        FileOperationResult result = await explorer(context).PreviewDeletionAsync(file);
        if (result.Errors.Count != 0)
            throw new McpException("delete_blocked", string.Join(Environment.NewLine, result.Errors));
        string? digest = await fingerprintAsync(saved, token);
        token.ThrowIfCancellationRequested();
        string confirmation = Convert.ToHexString(RandomNumberGenerator.GetBytes(24));
        DateTimeOffset expires = DateTimeOffset.UtcNow.AddMinutes(2);
        context.PendingFileDeletion = new McpContext.FileDeletion(confirmation, args["revision"]!.GetValue<string>(),
            file, saved, digest, expires);
        return new
        {
            path, confirmation, expires,
            savedPath = saved is null ? null : relative(context.Data, saved),
            unsavedChanges = context.Data.GetDocumentByPath(file)?.IsModified == true,
            effect = saved is null ? "Discard the unsaved resource without a recoverable copy."
                : "Recycle the last saved file and discard any unsaved edits.",
            undoAvailable = false
        };
    }

    private static async Task<object> deleteAsync(McpContext context, JsonObject args, CancellationToken token)
    {
        McpContext.FileDeletion? preview = context.PendingFileDeletion;
        context.PendingFileDeletion = null;
        string path = args["path"]!.GetValue<string>();
        if (preview is null || preview.Expires <= DateTimeOffset.UtcNow
            || preview.Confirmation != args["confirmation"]!.GetValue<string>()
            || preview.Revision != args["revision"]!.GetValue<string>() || relative(context.Data, preview.Path) != path)
            throw new McpException("invalid_confirmation", "Preview this deletion again on the same connection.");
        string file = resolveFile(context.Data, path, existing: true);
        string? saved = deletionTarget(context.Data, file);
        if (file != preview.Path || saved != preview.SavedFile || preview.Digest != await fingerprintAsync(saved, token))
            throw new McpException("stale_confirmation", "The target changed. Preview the deletion again.");
        token.ThrowIfCancellationRequested();
        return completed(await explorer(context).DeleteAsync([file]), path, false);
    }

    private static string? deletionTarget(ProjectDataStore data, string file)
    {
        checkFixedPath(data, file);
        if (!data.Worlds.MapPathPolicy.CanDeletePath(file))
            throw new McpException("protected_path", "Use Map List to delete maps and worlds.");
        data.AssetPaths.AssertCanWrite([file]);
        EditorDocument? document = data.GetDocumentByPath(file);
        if (document is null)
            return file;
        if (document.SavedState.InternalData is null)
        {
            if (Path.Exists(file))
                throw new McpException("delete_blocked", "An unrelated file occupies the unsaved path.");
            return null;
        }
        checkFixedPath(data, document.SavedPath);
        return document.SavedPath;
    }

    private static async Task<string?> fingerprintAsync(string? file, CancellationToken token)
    {
        if (file is null)
            return null;
        await using FileStream stream = File.OpenRead(file);
        return Convert.ToHexString(await SHA256.HashDataAsync(stream, token));
    }
}
