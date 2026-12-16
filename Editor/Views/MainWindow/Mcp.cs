using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.ApplicationLifetimes;
using Ludork.Composition;
using Ludork.Services.Mcp;
using System.Linq;

namespace Ludork.Views;

public partial class MainWindow
{
    private McpTasks? mcpTasks;
    internal EditorProjectSession McpSession => projectSession!;
    internal McpTasks McpTasks => mcpTasks ??= new McpTasks(projectSession!, projectOperations!, appendConsoleLine);
    internal bool HasProjectDialog => Application.Current?.ApplicationLifetime is IClassicDesktopStyleApplicationLifetime desktop
        && desktop.Windows.Any(child => child.IsDialog && child.IsVisible && ownedByProject(child));

    private bool ownedByProject(Window window)
    {
        for (Window? parent = window.Owner as Window; parent is not null; parent = parent.Owner as Window)
            if (parent == this)
                return true;
        return false;
    }
}
