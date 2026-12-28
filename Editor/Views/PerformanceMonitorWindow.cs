using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Threading;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Threading;

namespace Ludork.Views;

public sealed class PerformanceMonitorWindow : Window
{
    private readonly PerformanceMonitorCanvas canvas = new();
    private readonly Button local = action("PERFORMANCE_MONITOR_LOCAL");
    private readonly Button scan = action("PERFORMANCE_MONITOR_SCAN");
    private readonly Button attach = action("PERFORMANCE_MONITOR_ATTACH");
    private readonly ComboBox targets = new() { HorizontalAlignment = HorizontalAlignment.Stretch };
    private readonly TextBlock connectedTarget = new()
    {
        VerticalAlignment = VerticalAlignment.Center,
        TextTrimming = TextTrimming.CharacterEllipsis
    };
    private readonly TextBlock status = new()
    {
        FontSize = 12,
        TextWrapping = TextWrapping.Wrap,
        Margin = new Thickness(0, 5, 0, 0)
    };
    private readonly ProjectRunnerService runner;
    private long sourceGeneration;
    private bool closed;

    internal PerformanceMonitorSession Monitor { get; }
    internal bool IsLocal => !Monitor.IsRemote;
    internal object? LatestSummary => canvas.LatestSummary();

    internal PerformanceMonitorWindow(ProjectConfigService project, ProjectRunnerService runner, string gameTitle)
    {
        this.runner = runner;
        Monitor = new PerformanceMonitorSession(project);
        Title = LocaleService.Get("PERFORMANCE_MONITOR") + " — " + gameTitle;
        Width = 900;
        Height = 540;
        MinWidth = 740;
        MinHeight = 450;
        Background = EditorTheme.Brush("Background");
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        EditorWindowIcon.Apply(this);
        EditorLayoutService.AttachWindow(this, nameof(PerformanceMonitorWindow));

        Grid toolbar = new()
        {
            IsVisible = !project.IsStandalone,
            ColumnDefinitions = new ColumnDefinitions("Auto,Auto,*,Auto"),
            RowDefinitions = new RowDefinitions("Auto,Auto"),
            ColumnSpacing = 8,
            Margin = new Thickness(10, 9, 10, 6)
        };
        targets.PlaceholderText = LocaleService.Get("PERFORMANCE_MONITOR_TARGET");
        attach.Classes.Add("accent");
        Grid.SetColumn(scan, 1);
        Grid.SetColumn(targets, 2);
        Grid.SetColumn(connectedTarget, 2);
        Grid.SetColumn(attach, 3);
        Grid.SetRow(status, 1);
        Grid.SetColumnSpan(status, 4);
        toolbar.Children.Add(local);
        toolbar.Children.Add(scan);
        toolbar.Children.Add(targets);
        toolbar.Children.Add(connectedTarget);
        toolbar.Children.Add(attach);
        toolbar.Children.Add(status);
        Grid root = new() { RowDefinitions = new RowDefinitions("Auto,*") };
        Grid.SetRow(canvas, 1);
        root.Children.Add(toolbar);
        root.Children.Add(canvas);
        Content = root;

        scan.Click += async (_, _) => await Monitor.ScanAsync(CancellationToken.None);
        local.Click += (_, _) => Monitor.SelectLocal();
        targets.SelectionChanged += (_, _) => updateSelection();
        attach.Click += async (_, _) =>
        {
            if (Monitor.Current is not null)
                await Monitor.DetachAsync();
            else if (targets.SelectedItem is PerformanceTarget target)
                await Monitor.AttachAsync(target.Id, CancellationToken.None);
        };
        Monitor.Changed += refresh;
        Monitor.SourceChanged += changeSource;
        Monitor.SampleReceived += onDeviceSample;
        refresh();
    }

    private static Button action(string key) => new()
    {
        Content = LocaleService.Get(key),
        HorizontalContentAlignment = HorizontalAlignment.Center,
        VerticalAlignment = VerticalAlignment.Stretch,
        MinWidth = 82,
        Padding = new Thickness(12, 4)
    };

    private void updateSelection()
    {
        attach.IsEnabled = !Monitor.Busy && (Monitor.Current is not null || targets.SelectedItem is PerformanceTarget);
        ToolTip.SetTip(targets, targets.SelectedItem?.ToString());
    }

    private void refresh()
    {
        bool connected = Monitor.Current is not null;
        scan.IsEnabled = !Monitor.Busy && !connected;
        local.IsEnabled = Monitor.IsRemote && scan.IsEnabled;
        targets.IsEnabled = scan.IsEnabled && Monitor.Targets.Count > 0;
        if (!ReferenceEquals(targets.ItemsSource, Monitor.Targets))
        {
            targets.ItemsSource = Monitor.Targets;
            targets.SelectedIndex = Monitor.Targets.Count == 0 ? -1 : 0;
        }
        targets.IsVisible = !connected;
        connectedTarget.IsVisible = connected;
        connectedTarget.Text = Monitor.Current?.ToString();
        ToolTip.SetTip(connectedTarget, connectedTarget.Text);
        attach.Content = LocaleService.Get(connected ? "PERFORMANCE_MONITOR_DETACH" : "PERFORMANCE_MONITOR_ATTACH");
        string message = Monitor.Diagnostics.Count == 0 ? Monitor.Status
            : Monitor.Status + "  ·  " + string.Join("  ·  ", Monitor.Diagnostics);
        status.Text = !connected && Monitor.Source is PerformanceTarget source
            ? $"{LocaleService.Get("PERFORMANCE_MONITOR_HISTORY")} · {source.Device.Platform} · {source.Device.Name} · {source.Version}   |   {message}"
            : message;
        updateSelection();
    }

    private void changeSource()
    {
        Interlocked.Increment(ref sourceGeneration);
        canvas.ClearData();
        if (runner.CanSendCommand)
            _ = runner.SetPerformanceMonitoringAsync(IsLocal, runner.RunGeneration);
    }

    private void onDeviceSample(PerformanceSample sample, bool gap, bool reset)
    {
        if (reset)
            canvas.ClearData();
        canvas.AddSample(sample, gap);
    }

    internal void ClearLocalData()
    {
        if (!IsLocal)
            return;
        Interlocked.Increment(ref sourceGeneration);
        canvas.ClearData();
    }

    internal void AddLocalSample(PerformanceSample sample)
    {
        long generation = Interlocked.Read(ref sourceGeneration);
        long run = runner.RunGeneration;
        long connection = runner.ConnectionGeneration;
        Dispatcher.UIThread.Post(() =>
        {
            if (!closed && IsLocal && generation == sourceGeneration && run == runner.RunGeneration
                && connection == runner.ConnectionGeneration)
                canvas.AddSample(sample, false);
        });
    }

    protected override void OnKeyDown(KeyEventArgs args)
    {
        base.OnKeyDown(args);
        if (!args.Handled && !targets.IsDropDownOpen
            && (args.Key == Key.Escape || OperatingSystem.IsMacOS() && args.Key == Key.W && args.KeyModifiers == KeyModifiers.Meta))
        {
            args.Handled = true;
            Close();
        }
    }

    protected override void OnClosed(EventArgs args)
    {
        closed = true;
        Monitor.Dispose();
        base.OnClosed(args);
    }
}
