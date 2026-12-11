using Avalonia;
using Avalonia.Controls;
using Avalonia.Threading;
using Ludork.Plugin.Abstractions;
using Ludork.Services;
using System;

namespace Ludork.Views.Utils;

public sealed class LocalizedNameText : TextBlock
{
    public static readonly StyledProperty<DisplayNameKind> KindProperty =
        AvaloniaProperty.Register<LocalizedNameText, DisplayNameKind>(nameof(Kind));
    public static readonly StyledProperty<string?> KeyProperty =
        AvaloniaProperty.Register<LocalizedNameText, string?>(nameof(Key));
    public static readonly StyledProperty<string?> ExplicitNameProperty =
        AvaloniaProperty.Register<LocalizedNameText, string?>(nameof(ExplicitName));
    public static readonly StyledProperty<string?> PrefixProperty =
        AvaloniaProperty.Register<LocalizedNameText, string?>(nameof(Prefix));
    public static readonly StyledProperty<string?> SuffixProperty =
        AvaloniaProperty.Register<LocalizedNameText, string?>(nameof(Suffix));
    public static readonly StyledProperty<string?> FallbackTextProperty =
        AvaloniaProperty.Register<LocalizedNameText, string?>(nameof(FallbackText));

    private TopLevel? topLevel;

    public DisplayNameKind Kind
    {
        get => GetValue(KindProperty);
        set => SetValue(KindProperty, value);
    }

    public string? Key
    {
        get => GetValue(KeyProperty);
        set => SetValue(KeyProperty, value);
    }

    public string? ExplicitName
    {
        get => GetValue(ExplicitNameProperty);
        set => SetValue(ExplicitNameProperty, value);
    }

    public string? Prefix
    {
        get => GetValue(PrefixProperty);
        set => SetValue(PrefixProperty, value);
    }

    public string? Suffix
    {
        get => GetValue(SuffixProperty);
        set => SetValue(SuffixProperty, value);
    }

    public string? FallbackText
    {
        get => GetValue(FallbackTextProperty);
        set => SetValue(FallbackTextProperty, value);
    }

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change)
    {
        base.OnPropertyChanged(change);
        if (change.Property == KindProperty
            || change.Property == KeyProperty
            || change.Property == ExplicitNameProperty
            || change.Property == PrefixProperty
            || change.Property == SuffixProperty
            || change.Property == FallbackTextProperty)
        {
            update();
        }
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs args)
    {
        base.OnAttachedToVisualTree(args);
        topLevel = TopLevel.GetTopLevel(this);
        if (topLevel is not null)
            topLevel.Opened += onInvalidated;
        TextHintService.Invalidated += onInvalidated;
        update();
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs args)
    {
        if (topLevel is not null)
        {
            topLevel.Opened -= onInvalidated;
            topLevel = null;
        }
        TextHintService.Invalidated -= onInvalidated;
        base.OnDetachedFromVisualTree(args);
    }

    private void onInvalidated(object? sender, EventArgs args)
    {
        if (Dispatcher.UIThread.CheckAccess())
            update();
        else
            Dispatcher.UIThread.Post(update);
    }

    private void update()
    {
        string? key = Key;
        if (string.IsNullOrWhiteSpace(key))
        {
            Text = FallbackText ?? string.Empty;
            return;
        }
        string? projectPath = ProjectWindowContext.Find(this)?.GameData.ProjectPath;
        string resolved = DisplayNameService.Resolve(Kind, key, projectPath, ExplicitName);
        Text = string.Concat(Prefix, resolved, Suffix);
    }
}
