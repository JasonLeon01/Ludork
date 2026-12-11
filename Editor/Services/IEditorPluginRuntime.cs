using Ludork.Plugin.Abstractions;
using System.Collections.Generic;
using System.Threading.Tasks;

namespace Ludork.Services;

public interface IEditorPluginRuntime
{
    string? ResolveTextHint(TextHintContext context);
    string? ResolveDisplayName(DisplayNameContext context);
    IReadOnlyList<ProjectExportParticipant> GetExportParticipants(string projectPath);
    Task<PluginResult> ExecuteBeforeProjectOperationAsync(ProjectOperationContext context);
    IReadOnlyList<string> GetTemplateMergeFiles(ProjectTemplateMergeContext context);
    Task<PluginResult> ExecuteTemplateMergeAsync(ProjectTemplateMergeContext context);
}
