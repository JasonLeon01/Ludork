using System.Collections.Generic;
using System.IO;
using Ludork.Plugin.Abstractions;

namespace Ludork.Plugins.OfficialLocaleTools;

internal sealed class EditorLocaleCatalog
{
    public static EditorLocaleCatalog Node { get; } = new EditorLocaleCatalog(
        DisplayNameKind.BlueprintNode,
        "NodeLocale.xlsx",
        "NodeLocale");

    public static EditorLocaleCatalog Label { get; } = new EditorLocaleCatalog(
        DisplayNameKind.Label,
        "LabelLocale.xlsx",
        "LabelLocale");

    public static IReadOnlyList<EditorLocaleCatalog> All { get; } = new[]
    {
        Node,
        Label,
    };

    public EditorLocaleCatalog(
        DisplayNameKind kind,
        string workbookFileName,
        string outputDirectoryName)
    {
        Kind = kind;
        WorkbookFileName = workbookFileName;
        OutputDirectoryName = outputDirectoryName;
        WorkbookRelativePath = LocaleProjectPaths.LocaleDirectoryRelativePath + "/" + workbookFileName;
        OutputRelativeDirectory = LocaleProjectPaths.LocaleDirectoryRelativePath + "/" + outputDirectoryName;
    }

    public DisplayNameKind Kind { get; }
    public string WorkbookFileName { get; }
    public string OutputDirectoryName { get; }
    public string WorkbookRelativePath { get; }
    public string OutputRelativeDirectory { get; }

    public static EditorLocaleCatalog? TryGet(DisplayNameKind kind)
    {
        return kind switch
        {
            DisplayNameKind.BlueprintNode => Node,
            DisplayNameKind.Label => Label,
            _ => null,
        };
    }

    public string GetWorkbookPath(string projectPath)
    {
        return Path.Combine(projectPath, WorkbookRelativePath.Replace('/', Path.DirectorySeparatorChar));
    }

    public string GetOutputDirectory(string projectPath)
    {
        return Path.Combine(projectPath, OutputRelativeDirectory.Replace('/', Path.DirectorySeparatorChar));
    }
}
