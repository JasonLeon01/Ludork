using Avalonia.Controls;
using Avalonia.Layout;
using Ludork.Models;
using Ludork.Services;
using System;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

internal sealed class ParticleCurveSource : StackPanel
{
    private readonly ProjectDataStore gameData;
    private readonly JsonObject track;
    private readonly Action<string> commit;
    private readonly ComboBox resource = new() { Width = 186 };
    private readonly Button embed = new() { Content = LocaleService.Get("PARTICLE_EDIT_CURVE") };
    private string[] resourceKeys = [];
    private string channel = "";
    private bool refreshing;

    internal JsonObject Curve { get; private set; } = new();
    internal bool IsReference { get; private set; }
    internal event Action? SourceChanged;

    internal ParticleCurveSource(ProjectDataStore gameData, JsonObject track, Action<string> commit)
    {
        this.gameData = gameData;
        this.track = track;
        this.commit = commit;
        Orientation = Orientation.Horizontal;
        Spacing = 5;
        Children.Add(resource);
        Children.Add(embed);
        resource.SelectionChanged += (_, _) =>
        {
            if (refreshing || resource.SelectedIndex < 0)
                return;
            string key = resourceKeys[resource.SelectedIndex];
            set(key.Length == 0 ? ParticleAssetSchema.CreateCurve(channel) : JsonValue.Create(key));
            Load(channel);
        };
        embed.Click += (_, _) =>
        {
            Save();
            Load(channel);
        };
    }

    internal void Load(string channel)
    {
        refreshing = true;
        this.channel = channel;
        JsonNode? entry = track["curves"]?[channel];
        string? reference = JsonScalar.String(entry);
        string type = ParticleAssetSchema.GradientChannels.Contains(channel) ? "vector4Curve" : "curve";
        CurveSnapshot? shared = null;
        if (reference is not null && gameData.Assets.CurvesData.TryGetValue(reference, out CurveSnapshot? existing) && existing.Type == type)
            shared = existing;
        Curve = entry is JsonObject inline ? (JsonObject)inline.DeepClone()
            : shared?.ToJson() ?? ParticleAssetSchema.CreateCurve(channel);
        if (Curve["keys"] is JsonArray keys)
        {
            foreach (JsonObject key in keys.OfType<JsonObject>())
                key["value"] ??= AssetDataService.createCurveValue(type == "vector4Curve" ? 4 : 1,
                    ParticleAssetSchema.CurveDefault(channel));
        }
        IsReference = reference is not null;
        embed.IsVisible = shared is not null;
        resourceKeys = gameData.Assets.CurvesData.Where(pair => pair.Value.Type == type)
            .Select(pair => pair.Key).OrderBy(key => key, StringComparer.Ordinal).Prepend(string.Empty).ToArray();
        if (reference is not null && !resourceKeys.Contains(reference))
            resourceKeys = [.. resourceKeys, reference];
        resource.ItemsSource = resourceKeys.Select(key => key.Length == 0 ? LocaleService.Get("PARTICLE_INLINE_CURVE") : key).ToArray();
        resource.SelectedIndex = Array.IndexOf(resourceKeys, reference ?? string.Empty);
        ToolTip.SetTip(resource, reference);
        refreshing = false;
        SourceChanged?.Invoke();
    }

    internal void Save() => set(Curve.DeepClone());

    private void set(JsonNode value)
    {
        track["curves"] ??= new JsonObject();
        track["curves"]![channel] = value;
        commit(channel);
    }
}
