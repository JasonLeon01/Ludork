using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Security.Cryptography;
using System.Text.Json.Nodes;

namespace Ludork.Services.Mcp;

internal sealed partial class McpContext
{
    internal sealed record ComponentDeletion(string Token, string Revision, DateTimeOffset Expires,
        BlueprintComponentRemoval Removal);

    internal ComponentDeletion? PendingComponentDeletion { get; set; }
}

internal static partial class McpAuthoring
{
    private static IEnumerable<McpTool> componentTools()
    {
        (string, JsonObject, bool) key = ("key", McpSchema.String("Blueprint key without extension."), true);
        (string, JsonObject, bool) name = ("name", McpSchema.String("Exact name of a locally declared component."), true);
        yield return new McpTool("blueprint_component_rename",
            "Rename a component and update member overrides in descendant Blueprints and maps as one undoable edit.",
            McpAccess.Edit, McpSchema.Object(key, name, ("newName", McpSchema.String("New unique name."), true)),
            async (context, args, token) =>
            {
                token.ThrowIfCancellationRequested();
                string target = text(args, "key");
                CheckKey(context.Data, "Blueprints", target);
                string next = text(args, "newName");
                require(await context.Data.RenameBlueprintComponentAsync(target, text(args, "name"), next),
                    "The component name did not change.");
                return new { key = target, name = next };
            });
        yield return new McpTool("blueprint_component_delete_preview",
            "Review a component and all dependent overrides before removal. Returns a single-use confirmation.",
            McpAccess.Edit, McpSchema.Object(key, name), async (context, args, token) =>
            {
                context.PendingComponentDeletion = null;
                string target = text(args, "key");
                CheckKey(context.Data, "Blueprints", target);
                BlueprintComponentRemoval removal = await context.Data.PreviewBlueprintComponentRemovalAsync(target, text(args, "name"));
                token.ThrowIfCancellationRequested();
                string confirmation = Convert.ToHexString(RandomNumberGenerator.GetBytes(24));
                DateTimeOffset expires = DateTimeOffset.UtcNow.AddMinutes(2);
                context.PendingComponentDeletion = new(confirmation, text(args, "revision"), expires, removal);
                return new { key = target, component = removal.Component, references = removal.References, confirmation, expires };
            }, Preview: true);
        yield return new McpTool("blueprint_component_delete",
            "Remove the previewed component and its listed overrides together. Undo on the declaring Blueprint.",
            McpAccess.Edit, McpSchema.Object(key, name,
                ("confirmation", McpSchema.String("Token from blueprint_component_delete_preview on this connection."), true)),
            async (context, args, token) =>
            {
                McpContext.ComponentDeletion? preview = context.PendingComponentDeletion;
                context.PendingComponentDeletion = null;
                if (preview is null || preview.Token != text(args, "confirmation") || preview.Expires <= DateTimeOffset.UtcNow
                    || preview.Revision != text(args, "revision") || preview.Removal.Key != text(args, "key")
                    || preview.Removal.Name != text(args, "name"))
                    throw new McpException("invalid_confirmation", "Preview the component deletion again on this connection.");
                token.ThrowIfCancellationRequested();
                require(await context.Data.RemoveBlueprintComponentAsync(preview.Removal), "Component deletion failed.");
                return new { key = preview.Removal.Key, removed = preview.Removal.Name };
            });
    }
}
