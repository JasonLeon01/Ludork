using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Threading;
using Ludork.Plugin.Abstractions;
using Ludork.Services;
using Ludork.Views.Utils;
using System;

namespace Ludork.Controls;

internal sealed class BlueprintVariableNameLabel : TextBlock
{
    private readonly DisplayNameKind? kind;
    private readonly string variableName;
    private readonly string? explicitName;
    private readonly DispatcherTimer timer = new()
    {
        Interval = TimeSpan.FromSeconds(5),
    };
    private string displayName;
    private TopLevel? topLevel;

    public BlueprintVariableNameLabel(string display, string variable)
    {
        displayName = display;
        variableName = variable;
        Text = display;
        Foreground = EditorTheme.Brush("TextMuted");
        timer.Tick += (_, _) => showDisplayName();
        updateCursor();
    }

    public BlueprintVariableNameLabel(
        DisplayNameKind kind,
        string variable,
        string? explicitName = null)
    {
        this.kind = kind;
        variableName = variable;
        this.explicitName = explicitName;
        displayName = explicitName ?? EditorDisplayName.Format(variable);
        Text = displayName;
        Foreground = EditorTheme.Brush("TextMuted");
        timer.Tick += (_, _) => showDisplayName();
        updateCursor();
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs args)
    {
        base.OnAttachedToVisualTree(args);
        if (kind is null)
            return;
        topLevel = TopLevel.GetTopLevel(this);
        if (topLevel is not null)
            topLevel.Opened += onInvalidated;
        TextHintService.Invalidated += onInvalidated;
        refreshDisplayName();
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs args)
    {
        timer.Stop();
        if (topLevel is not null)
        {
            topLevel.Opened -= onInvalidated;
            topLevel = null;
        }
        TextHintService.Invalidated -= onInvalidated;
        base.OnDetachedFromVisualTree(args);
    }

    protected override void OnPointerPressed(PointerPressedEventArgs args)
    {
        base.OnPointerPressed(args);
        if (!args.GetCurrentPoint(this).Properties.IsLeftButtonPressed
            || string.Equals(displayName, variableName, StringComparison.Ordinal))
        {
            return;
        }
        if (string.Equals(Text, variableName, StringComparison.Ordinal))
        {
            showDisplayName();
        }
        else
        {
            Text = variableName;
            timer.Stop();
            timer.Start();
        }
        args.Handled = true;
    }

    private void onInvalidated(object? sender, EventArgs args)
    {
        if (Dispatcher.UIThread.CheckAccess())
            refreshDisplayName();
        else
            Dispatcher.UIThread.Post(refreshDisplayName);
    }

    private void refreshDisplayName()
    {
        if (kind is not DisplayNameKind resolvedKind)
            return;
        string? projectPath = ProjectWindowContext.Find(this)?.GameData.ProjectPath;
        displayName = DisplayNameService.Resolve(
            resolvedKind,
            variableName,
            projectPath,
            explicitName);
        updateCursor();
        if (!timer.IsEnabled || string.Equals(displayName, variableName, StringComparison.Ordinal))
            showDisplayName();
    }

    private void updateCursor()
    {
        Cursor = !string.Equals(displayName, variableName, StringComparison.Ordinal)
            ? new Cursor(StandardCursorType.Hand)
            : null;
    }

    private void showDisplayName()
    {
        timer.Stop();
        Text = displayName;
    }
}
