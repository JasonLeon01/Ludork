using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Threading;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Diagnostics;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;
using EditorZoomInput = Ludork.Plugin.Avalonia.EditorZoomInput;

namespace Ludork.Controls;

public sealed partial class ParticleEditor
{
    private readonly ParticlePreviewSurface previewSurface = new();
    private readonly ParticleDebugPanel debugParameters = new();
    private readonly TextBlock previewStatus = new() { TextWrapping = TextWrapping.Wrap, Foreground = EditorTheme.Brush("TextMuted"), Margin = new Thickness(12), IsHitTestVisible = false };
    private string? previewMessage;
    private readonly TextBlock statistics = new() { Foreground = EditorTheme.Brush("TextMuted"), Margin = new Thickness(6), TextWrapping = TextWrapping.Wrap };
    private readonly Button playButton = new() { Content = LocaleService.Get("PARTICLE_PLAY") };
    private readonly Slider timeline = new() { Minimum = 0, Maximum = 10 };
    private readonly NumericUpDown seekTime = EditorInputs.CreateNumericUpDown(0, 0, 3600, 0.1m);
    private readonly NumericUpDown playbackSpeed = EditorInputs.CreateNumericUpDown(1, 0.01m, 16, 0.1m);
    private readonly NumericUpDown previewZoom = EditorInputs.CreateNumericUpDown(1, 0.05m, 32, 0.1m);
    private readonly Stopwatch playbackClock = new();
    private readonly DispatcherTimer playbackTimer = new() { Interval = TimeSpan.FromMilliseconds(16) };
    private ParticlePreviewClient? previewClient;
    private CancellationTokenSource? previewLifetime;
    private Task previewWorker = Task.CompletedTask;
    private bool workerRunning;
    private bool pendingLoad;
    private bool invalidPreviewAsset;
    private bool pendingSeek;
    private bool pendingRender;
    private bool playing;
    private bool syncingTime;
    private double currentTime;
    private double targetTime;
    private double pendingDelta;
    private double lastClockTime;
    private double previewSpan;
    private double timelineThumbWidth;
    private long generation;
    private long sentParameterRevision;
    private readonly CheckBox distortionPreview = new()
    {
        Content = LocaleService.Get("PARTICLE_DISTORTION_PREVIEW"), IsChecked = true,
    };
    private string backgroundTexture = "";
    private int frameWidth => Math.Clamp((int)previewSurface.Bounds.Width, 360, 1920);
    private int frameHeight => Math.Clamp((int)previewSurface.Bounds.Height, 240, 1080);

    private Control createPreviewOptions()
    {
        StackPanel panel = new() { Spacing = 4 };
        panel.Children.Add(solo);
        mute.IsCheckedChanged += (_, _) => stopSounds();
        panel.Children.Add(mute);
        addRibbonPreview(panel);
        distortionPreview.IsCheckedChanged += (_, _) => requestRender();
        panel.Children.Add(distortionPreview);
        AssetFileEditor picker = imagePicker(backgroundTexture, path =>
        {
            backgroundTexture = path;
            requestRender();
            return true;
        }, "PARTICLE_SELECT_BACKGROUND", preview: false);
        field(panel, "previewBackground", picker);
        panel.Children.Add(hint("PARTICLE_PREVIEW_BACKGROUND_HINT"));
        return panel;
    }

    private Control createPreview()
    {
        Grid root = new() { ColumnDefinitions = new ColumnDefinitions("*,Auto") };
        previewSurface.MinWidth = 0;
        Grid.SetColumnSpan(previewSurface, 2);
        root.Children.Add(previewSurface);
        root.Children.Add(previewStatus);
        Grid.SetColumn(debugParameters, 1);
        root.Children.Add(debugParameters);
        debugParameters.ExpandedChanged += expanded => Grid.SetColumnSpan(previewSurface, expanded ? 1 : 2);
        debugParameters.Changed += requestRender;
        previewSurface.Focusable = true;
        previewSurface.PointerPressed += (_, _) => previewSurface.Focus();
        EditorZoomInput.BindReset(previewSurface, () => previewZoom.Value = 1);
        previewSurface.SizeChanged += (_, _) => requestRender();
        return root;
    }

    private Control createPlaybackToolbar()
    {
        StackPanel panel = new() { Spacing = 4 };
        WrapPanel actions = new() { Orientation = Orientation.Horizontal, Margin = new Thickness(6) };
        playButton.Click += (_, _) => setPlaying(!playing);
        actions.Children.Add(playButton);
        actions.Children.Add(button("PARTICLE_STOP", () => { setPlaying(false); requestSeek(0); }));
        actions.Children.Add(button("PARTICLE_RESTART", () => { requestSeek(0); setPlaying(true); }));
        actions.Children.Add(button("PARTICLE_STEP", () =>
        {
            setPlaying(false);
            requestSeek(currentTime + 1 / JsonScalar.Number(data, "simulationRate", 60));
        }));
        Button addTimeTag = new() { Content = LocaleService.Get("ADD_TIME_TAG") };
        addTimeTag.Click += async (_, _) =>
        {
            setPlaying(false);
            await timeTags.AddAsync(pendingSeek ? targetTime : currentTime);
        };
        actions.Children.Add(addTimeTag);
        seekTime.Width = 90;
        playbackSpeed.Width = 82;
        previewZoom.Width = 82;
        actions.Children.Add(new TextBlock { Text = "s", VerticalAlignment = VerticalAlignment.Center });
        actions.Children.Add(seekTime);
        actions.Children.Add(new TextBlock { Text = "×", VerticalAlignment = VerticalAlignment.Center });
        actions.Children.Add(playbackSpeed);
        actions.Children.Add(new TextBlock { Text = LocaleService.Get("PARTICLE_ZOOM"), VerticalAlignment = VerticalAlignment.Center });
        actions.Children.Add(previewZoom);
        foreach (Control child in actions.Children)
            child.Margin = new Thickness(0, 0, 5, 4);
        seekTime.ValueChanged += (_, _) =>
        {
            if (!syncingTime && seekTime.Value is decimal value)
            {
                setPlaying(false);
                requestSeek((double)value);
            }
        };
        timeline.ValueChanged += (_, _) =>
        {
            if (!syncingTime)
            {
                setPlaying(false);
                requestSeek(timeline.Value);
            }
        };
        timeline.TemplateApplied += (_, args) =>
        {
            if (args.NameScope.Find<Track>("PART_Track")?.Thumb is Thumb thumb)
                thumb.SizeChanged += (_, _) =>
                {
                    timelineThumbWidth = thumb.Bounds.Width;
                    updateTagScale();
                };
        };
        previewZoom.ValueChanged += (_, _) => requestRender();
        playbackSpeed.ValueChanged += (_, _) => requestRender();
        playbackTimer.Tick += (_, _) =>
        {
            double now = playbackClock.Elapsed.TotalSeconds;
            releaseSounds(now);
            if (playing)
            {
                pendingDelta += Math.Min(0.25, Math.Max(0, now - lastClockTime));
                schedulePreview();
            }
            lastClockTime = now;
        };
        panel.Children.Add(actions);
        panel.Children.Add(timeTags);
        panel.Children.Add(timeline);
        panel.Children.Add(statistics);
        return panel;
    }

    private double snapTagTime(double time)
    {
        double rate = Math.Max(1, JsonScalar.Number(data, "simulationRate", 60));
        return Math.Min(timeline.Maximum, Math.Round(time * rate) / rate);
    }

    private void updateTagScale() =>
        timeTags.SetScale((timeTags.Bounds.Width - timelineThumbWidth) / timeline.Maximum, timelineThumbWidth / 2);

    private void syncTimeline()
    {
        syncingTime = true;
        timeline.Maximum = Math.Ceiling(Math.Max(previewSpan, Math.Max(currentTime, targetTime)));
        timeline.Value = currentTime;
        seekTime.Value = (decimal)Math.Min(currentTime, 3600);
        updateTagScale();
        syncingTime = false;
    }

    private void setPreviewStatus(string? message)
    {
        previewMessage = message;
        previewStatus.Text = message ?? soundError ?? string.Empty;
        previewStatus.IsVisible = previewStatus.Text.Length > 0;
    }

    private void initializePlayback()
    {
        previewLifetime = new CancellationTokenSource();
        previewClient = new ParticlePreviewClient(runtime);
        setPreviewStatus(LocaleService.Get("LOADING"));
        runtime.Changed += onPreviewRuntimeChanged;
        playbackClock.Restart();
        lastClockTime = 0;
        requestLoad();
    }

    private void onPreviewRuntimeChanged(object? sender, EventArgs args)
    {
        if (!Dispatcher.UIThread.CheckAccess())
        {
            Dispatcher.UIThread.Post(() => onPreviewRuntimeChanged(sender, args));
            return;
        }
        if (previewClient is null)
            return;
        if (runtime.IsReady)
            requestLoad();
        else
        {
            setPlaying(false);
            previewSurface.Clear();
            setPreviewStatus(runtime.StatusMessage);
        }
    }

    private void setPlaying(bool value)
    {
        playing = value;
        playButton.Content = LocaleService.Get(value ? "PARTICLE_PAUSE" : "PARTICLE_PLAY");
        pendingDelta = 0;
        lastClockTime = playbackClock.Elapsed.TotalSeconds;
        if (value)
            playbackTimer.Start();
        else
        {
            playbackTimer.Stop();
            stopSounds();
        }
    }

    private void requestLoad()
    {
        stopSounds();
        mute.IsVisible = soundTracks.Count > 0;
        ribbonGuides.IsVisible = tracks.OfType<JsonObject>().Any(item => item["ribbon"] is JsonObject);
        motionPanel.IsVisible = tracks.OfType<JsonObject>().Any(ParticleAssetSchema.IsTrail);
        debugParameters.Reload(tracks);
        previewSpan = Math.Max(1, timeTags.MaximumTime);
        ILookup<string, JsonObject> children = tracks.OfType<JsonObject>()
            .Where(item => item["subEmitter"] is JsonObject && JsonScalar.Bool(item["enabled"], true))
            .ToLookup(item => JsonScalar.String(item["subEmitter"]!["sourceTrack"], ""), StringComparer.Ordinal);
        foreach (JsonObject item in tracks.OfType<JsonObject>())
        {
            if (item["subEmitter"] is JsonObject)
                continue;
            double end = JsonScalar.Number(item, "delay", 0) + JsonScalar.Number(item, "duration", 2);
            double lifetime = JsonScalar.Number(item["lifetime"]?[1], 2);
            double tail = item["ribbon"] is JsonObject ribbon ? JsonScalar.Number(ribbon, "tailTime", 0.12) : 0;
            foreach (JsonObject child in children[JsonScalar.String(item, "name", "Track")])
            {
                double wait = JsonScalar.String(child["subEmitter"]?["event"]) == "death" ? lifetime : 0;
                tail = Math.Max(tail, wait + JsonScalar.Number(child["lifetime"]?[1], 2));
            }
            previewSpan = Math.Max(previewSpan, JsonScalar.Bool(item["loop"], true) ? Math.Max(10, end + tail) : end + tail);
        }
        syncTimeline();
        if (previewClient is null)
            return;
        generation++;
        pendingLoad = true;
        if (!pendingSeek)
            targetTime = currentTime;
        pendingSeek = false;
        pendingDelta = 0;
        schedulePreview();
    }

    private void requestSeek(double time)
    {
        stopSounds();
        generation++;
        pendingSeek = true;
        pendingDelta = 0;
        targetTime = time;
        schedulePreview();
    }

    private void requestRender()
    {
        pendingRender = true;
        schedulePreview();
    }

    private void schedulePreview()
    {
        if (!workerRunning && previewClient is not null && previewLifetime is { IsCancellationRequested: false })
            previewWorker = runPreviewAsync(previewClient, previewLifetime.Token);
    }

    private JsonObject previewAsset()
    {
        JsonObject asset = ParticlePreviewAssetBuilder.Build(data, gameData.Assets.CurvesData);
        string? error = JsonScalar.String(asset["previewError"]);
        invalidPreviewAsset = error is not null;
        if (error is not null)
            throw new InvalidOperationException(error);
        return asset;
    }

    private async Task runPreviewAsync(ParticlePreviewClient client, CancellationToken token)
    {
        workerRunning = true;
        long revision = generation;
        try
        {
            while (!token.IsCancellationRequested && (pendingLoad || pendingSeek || pendingRender || pendingDelta > 0))
            {
                revision = generation;
                string command = pendingLoad || invalidPreviewAsset ? RuntimeConstants.PreviewLoad
                    : pendingSeek ? RuntimeConstants.PreviewSeek
                    : pendingDelta > 0 ? RuntimeConstants.PreviewAdvance
                    : RuntimeConstants.PreviewRender;
                JsonObject? asset = command == RuntimeConstants.PreviewLoad ? previewAsset() : null;
                string? soloTrack = asset is not null && solo.IsChecked == true && track is JsonObject selected
                    ? JsonScalar.String(selected, "name", "Track") : null;
                long parameterRevision = debugParameters.Revision;
                JsonObject? parameters = asset is not null || parameterRevision != sentParameterRevision
                    ? debugParameters.Snapshot() : null;
                double delta = pendingDelta;
                double target = targetTime;
                pendingRender = false;
                if (command == RuntimeConstants.PreviewLoad)
                    pendingLoad = false;
                if (command == RuntimeConstants.PreviewAdvance)
                    pendingDelta = 0;
                string? soloSound = asset is not null && solo.IsChecked == true && soundTrack is JsonObject sound
                    ? JsonScalar.String(sound, "name", string.Empty) : null;
                long audioRevision = soundRevision;
                ParticlePreviewOptions options = new(motion, trailPosition.X, trailPosition.Y, trailBreak,
                    ribbonGuides.IsChecked == true,
                    command == RuntimeConstants.PreviewAdvance && playing && mute.IsVisible && mute.IsChecked != true, soloSound);
                trailBreak = false;
                ParticlePreviewFrame? frame = await client.RenderAsync(command, revision, frameWidth, frameHeight,
                    (double)(previewZoom.Value ?? 1), (double)(playbackSpeed.Value ?? 1), Key, asset,
                    soloTrack, parameters, target, delta, token, distortionPreview.IsChecked == true, backgroundTexture, options);
                if (revision != generation || frame is null)
                    continue;
                sentParameterRevision = parameterRevision;
                if (command == RuntimeConstants.PreviewLoad && target > 0)
                    pendingSeek = true;
                if (command == RuntimeConstants.PreviewSeek)
                    pendingSeek = frame.Seeking;
                currentTime = frame.Time;
                previewSurface.SetFrame(frame);
                setPreviewStatus(frame.Seeking ? LocaleService.Get("PARTICLE_SEEKING") : null);
                if (options.PlaySounds && audioRevision == soundRevision)
                    foreach (string assetPath in frame.SoundEvents)
                        playSound(assetPath);
                syncTimeline();
                string alive = frame.AliveCount?.ToString() ?? "—";
                string sampledTime = frame.SampledTime?.ToString("0.00") ?? "—";
                string simulation = frame.GpuSimulationMilliseconds?.ToString("0.00") ?? "—";
                string draw = frame.GpuDrawMilliseconds?.ToString("0.00") ?? "—";
                statistics.Text = LocaleService.Get("PARTICLE_STATS")
                    .Replace("{alive}", alive, StringComparison.Ordinal).Replace("{capacity}", frame.Capacity.ToString(), StringComparison.Ordinal)
                    .Replace("{sampledTime}", sampledTime, StringComparison.Ordinal)
                    .Replace("{simulation}", simulation, StringComparison.Ordinal).Replace("{draw}", draw, StringComparison.Ordinal)
                    .Replace("{readback}", frame.ReadbackMilliseconds.ToString("0.00"), StringComparison.Ordinal)
                    .Replace("{transfer}", frame.TransferMilliseconds.ToString("0.00"), StringComparison.Ordinal);
                if (frame.RibbonCapacity > 0)
                    statistics.Text += " · " + LocaleService.Get("PARTICLE_RIBBON_STATS")
                        .Replace("{count}", frame.RibbonPointCount.ToString()).Replace("{capacity}", frame.RibbonCapacity.ToString());
                if (pendingSeek)
                    await Task.Yield();
            }
        }
        catch (OperationCanceledException) when (token.IsCancellationRequested)
        {
        }
        catch (Exception exception) when (PreviewHostConnection.IsProtocolException(exception) || exception is InvalidOperationException)
        {
            if (!token.IsCancellationRequested && (revision == generation || !pendingLoad))
            {
                pendingLoad = pendingSeek = pendingRender = false;
                setPlaying(false);
                previewSurface.Clear();
                setPreviewStatus(exception.Message);
            }
        }
        finally
        {
            workerRunning = false;
            if (!token.IsCancellationRequested && pendingLoad)
                schedulePreview();
        }
    }

    private async void disposePlayback()
    {
        runtime.Changed -= onPreviewRuntimeChanged;
        setPlaying(false);
        CancellationTokenSource? lifetime = previewLifetime;
        ParticlePreviewClient? client = previewClient;
        previewLifetime = null;
        previewClient = null;
        lifetime?.Cancel();
        if (client is not null)
            await client.DisposeAsync();
        await previewWorker;
        lifetime?.Dispose();
    }
}
