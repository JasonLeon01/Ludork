using Ludork.Plugin.Abstractions;

namespace Ludork.Services;

public static class DisplayNameService
{
    public static string Resolve(
        DisplayNameKind kind,
        string key,
        string? projectPath,
        string? explicitName = null)
    {
        if (string.IsNullOrWhiteSpace(key))
            return explicitName ?? key;
        IEditorPluginRuntime? runtime = TextHintService.Runtime;
        if (runtime is not null && !string.IsNullOrEmpty(projectPath))
        {
            string? resolved = runtime.ResolveDisplayName(new DisplayNameContext(
                projectPath,
                LocaleService.CurrentLanguage,
                kind,
                key,
                explicitName));
            if (!string.IsNullOrWhiteSpace(resolved))
                return resolved;
        }
        return explicitName ?? EditorDisplayName.Format(key);
    }
}
