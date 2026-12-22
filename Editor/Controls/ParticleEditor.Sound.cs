using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.Controls;

public sealed partial class ParticleEditor
{
    private readonly CheckBox mute = new() { Content = LocaleService.Get("PARTICLE_MUTE") };
    private readonly List<(IAnimationAudioPlayback Player, double End)> activeSounds = [];
    private readonly Dictionary<string, double?> soundDurations = new(StringComparer.Ordinal);
    private string? soundError;
    private long soundRevision;

    private void showSoundTrack(JsonObject sound)
    {
        module("PARTICLE_SOUND", fields =>
        {
            addText(fields, sound, "name");
            addBool(fields, sound, "enabled", true);
            addNumber(fields, sound, "loopPeriod", 0, 0, 3600, 0.01);
            fields.Children.Add(hint("PARTICLE_SOUND_HINT"));
        }, true);
        DockPanel panel = new() { Margin = new Thickness(8) };
        Button add = new() { Content = LocaleService.Get("PARTICLE_ADD_EVENT") };
        add.Click += async (_, _) => await addSoundEvents(sound);
        WrapPanel actions = new() { Margin = new Thickness(0, 0, 0, 6) };
        actions.Children.Add(add);
        actions.Children.Add(new TextBlock
        {
            Text = LocaleService.Get("PARTICLE_EVENT_HINT"), TextWrapping = TextWrapping.Wrap,
            Margin = new Thickness(8, 0), VerticalAlignment = VerticalAlignment.Center,
            Foreground = EditorTheme.Brush("TextMuted"),
        });
        DockPanel.SetDock(actions, Dock.Top);
        panel.Children.Add(actions);
        StackPanel rows = new() { Spacing = 4 };
        panel.Children.Add(new ScrollViewer { Content = rows, HorizontalScrollBarVisibility = ScrollBarVisibility.Auto });
        if (sound["events"] is JsonArray events)
        {
            string[] assets = events.OfType<JsonObject>().Select(item => JsonScalar.String(item, "asset", string.Empty)).Distinct(StringComparer.Ordinal).ToArray();
            foreach ((string asset, double? duration) in EditorValidationBatch.RunFiles(assets, asset => (asset, readSoundDuration(asset))))
                soundDurations[asset] = duration;
            foreach (JsonObject item in events.OfType<JsonObject>())
                rows.Children.Add(soundEventRow(sound, events, item));
        }
        curveHost.Content = panel;
    }

    private Grid soundEventRow(JsonObject sound, JsonArray events, JsonObject item)
    {
        int index = events.IndexOf(item);
        Grid row = new()
        {
            ColumnDefinitions = new ColumnDefinitions("Auto,Auto,*,Auto"), ColumnSpacing = 6,
            Background = EditorTheme.Brush("Surface"), MinWidth = 350, Margin = new Thickness(0, 1),
        };
        Button seek = button("PARTICLE_EVENT_SEEK", () =>
        {
            setPlaying(false);
            requestSeek(JsonScalar.Number(item, "time"));
        });
        row.Children.Add(seek);
        NumericUpDown time = numeric(JsonScalar.Number(item, "time"), 0, 3600, 0.01);
        time.Width = 112;
        time.FormatString = "0.#######";
        ToolTip.SetTip(time, LocaleService.Get("PARTICLE_FIELD_TIME"));
        HistoryMergeBehavior.Attach(time, gameData);
        time.ValueChanged += (_, _) =>
        {
            if (time.Value is decimal value && ReferenceEquals(item.Root, data))
            {
                item["time"] = (double)value;
                commitFields(item, "time");
            }
        };
        Grid.SetColumn(time, 1);
        row.Children.Add(time);
        TextBlock duration = new() { VerticalAlignment = VerticalAlignment.Center, MinWidth = 65 };
        void updateDuration(string asset) => duration.Text = soundDurations.GetValueOrDefault(asset) is double seconds
            ? $"{seconds:0.###} s" : "—";
        string asset = JsonScalar.String(item, "asset", string.Empty);
        updateDuration(asset);
        AssetFileEditor picker = new(null, gameData, asset, null, FileSelectorDialog.AudioFilesFilter(), path =>
        {
            if (path.Length == 0 || !ReferenceEquals(item.Root, data))
                return false;
            item["asset"] = path;
            soundDurations[path] = readSoundDuration(path);
            updateDuration(path);
            commitFields(item, "asset");
            return true;
        }, title: LocaleService.Get("ADD_AUDIO"), showPreview: false);
        Grid.SetColumn(picker, 2);
        row.Children.Add(picker);
        Grid.SetColumn(duration, 3);
        row.Children.Add(duration);
        MenuItem operation(string label, int? target, bool duplicate = false)
        {
            MenuItem option = new() { Header = LocaleService.Get(label) };
            option.IsEnabled = target is null || duplicate || target >= 0 && target < events.Count;
            option.Click += (_, _) =>
            {
                if (!ReferenceEquals(sound, soundTrack) || !ReferenceEquals(item.Parent, events))
                    return;
                if (!duplicate)
                    events.Remove(item);
                if (target is int destination)
                    events.Insert(destination, duplicate ? item.DeepClone() : item);
                commitFields(sound, "events");
                buildProperties();
            };
            return option;
        }
        row.ContextMenu = new ContextMenu
        {
            ItemsSource = new[]
            {
                operation("MOVE_UP", index - 1), operation("MOVE_DOWN", index + 1),
                operation("DUPLICATE", index + 1, true), operation("DELETE", null),
            },
        };
        row.AddHandler(InputElement.ContextRequestedEvent, (_, args) =>
        {
            row.ContextMenu.Placement = args.TryGetPosition(row, out Point _) ? PlacementMode.Pointer : PlacementMode.Bottom;
            row.ContextMenu.Open(row);
            args.Handled = true;
        }, RoutingStrategies.Tunnel);
        return row;
    }

    private async Task addSoundEvents(JsonObject sound)
    {
        if (TopLevel.GetTopLevel(this) is not Window owner)
            return;
        setPlaying(false);
        string root = Path.Combine(gameData.ProjectPath, "Assets");
        string folder = gameData.AssetPaths.ResolveLogicalPath(Path.Combine(root, "Sounds"));
        string[]? files = await FileSelectorDialog.ShowMultipleAsync(owner, root,
            FileSelectorDialog.AudioFilesFilter(), LocaleService.Get("ADD_AUDIO"),
            gameData.AssetPaths.DirectoryExists(folder) ? folder : root, gameData.AssetPaths);
        if (files is not { Length: > 0 } || !ReferenceEquals(sound, soundTrack))
            return;
        double period = JsonScalar.Number(sound, "loopPeriod");
        double time = pendingSeek ? targetTime : currentTime;
        if (period > 0)
            time %= period;
        sound["events"] ??= new JsonArray();
        JsonArray events = sound["events"]!.AsArray();
        foreach (string path in files)
            if (gameData.AssetPaths.TryFromProjectFile(path, out string asset))
                events.Add(new JsonObject { ["time"] = time, ["asset"] = asset });
        commitFields(sound, "events");
        buildProperties();
    }

    private double? readSoundDuration(string asset)
    {
        if (!gameData.AssetPaths.TryResolveAsset(asset, out string path))
            return null;
        try
        {
            return AnimationAudioPlayback.GetDuration(path);
        }
        catch (Exception error) when (isAudioError(error))
        {
            return null;
        }
    }

    private static bool isAudioError(Exception error) => error is IOException or InvalidDataException or FormatException
        or ArgumentException or InvalidOperationException or NotSupportedException or UnauthorizedAccessException
        or System.Runtime.InteropServices.COMException or NAudio.MmException;

    private void playSound(string asset)
    {
        if (!gameData.AssetPaths.TryResolveAsset(asset, out string path))
        {
            showSoundError(asset, "PARTICLE_SOUND_MISSING");
            return;
        }
        string failure = "PARTICLE_SOUND_DURATION_FAILED";
        try
        {
            if (!soundDurations.TryGetValue(asset, out double? duration) || duration is not > 0)
                soundDurations[asset] = duration = AnimationAudioPlayback.GetDuration(path);
            if (duration is not > 0 || !double.IsFinite(duration.Value))
            {
                showSoundError(asset, failure);
                return;
            }
            failure = "PARTICLE_SOUND_CREATE_FAILED";
            if (AnimationAudioPlayback.Create(path, 0) is IAnimationAudioPlayback playback)
                activeSounds.Add((playback, playbackClock.Elapsed.TotalSeconds + duration.Value));
            else
                showSoundError(asset, failure);
        }
        catch (Exception error) when (isAudioError(error))
        {
            showSoundError(asset, failure, error.Message);
        }
    }

    private void showSoundError(string asset, string reason, string? details = null)
    {
        soundError = LocaleService.Get(reason).Replace("{path}", asset, StringComparison.Ordinal);
        if (!string.IsNullOrWhiteSpace(details))
            soundError += Environment.NewLine + details;
        setPreviewStatus(previewMessage);
    }

    private void stopSounds()
    {
        soundRevision++;
        releaseSounds(double.PositiveInfinity);
        if (soundError is not null)
        {
            soundError = null;
            setPreviewStatus(previewMessage);
        }
    }

    private void releaseSounds(double time)
    {
        for (int index = activeSounds.Count - 1; index >= 0; index--)
        {
            if (activeSounds[index].End > time)
                continue;
            activeSounds[index].Player.Dispose();
            activeSounds.RemoveAt(index);
        }
    }
}
