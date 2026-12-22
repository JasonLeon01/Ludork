using Avalonia.Controls;
using Avalonia.Layout;
using Ludork.Models;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.Controls;

public sealed partial class ParticleEditor
{
    private JsonObject[] childTracks(JsonObject parent)
    {
        string name = JsonScalar.String(parent, "name", "Track");
        return tracks.OfType<JsonObject>().Where(item => item["subEmitter"] is JsonObject sub &&
            JsonScalar.String(sub, "sourceTrack", string.Empty) == name && !ReferenceEquals(item, parent)).ToArray();
    }

    private void renameParent(JsonObject owner, JsonObject[] children, string name)
    {
        List<JsonDataEdit> edits = [.. EditorJsonEdits.Properties(data, owner, "name")];
        foreach (JsonObject child in children)
        {
            JsonObject sub = (JsonObject)child["subEmitter"]!;
            sub["sourceTrack"] = name;
            edits.AddRange(EditorJsonEdits.Properties(data, sub, "sourceTrack"));
        }
        commitEdits(edits);
    }

    private async Task removeTrackAsync(JsonObject current)
    {
        if (current.Parent is JsonArray list && ReferenceEquals(list, data["soundTracks"]))
        {
            int position = list.IndexOf(current);
            list.RemoveAt(position);
            commit(tracks.Count + position);
            return;
        }
        int index = tracks.IndexOf(current);
        if (index < 0)
            return;
        JsonObject[] children = childTracks(current);
        if (children.Length > 0)
        {
            long revision = document.Revision;
            if (TopLevel.GetTopLevel(this) is not Window window ||
                !await ConfirmationDialog.ShowAsync(window, LocaleService.Get("PARTICLE_REMOVE_TRACK"),
                    LocaleService.Get("PARTICLE_DELETE_CHILDREN_CONFIRM").Replace("{parent}", JsonScalar.String(current, "name", "Track")),
                    details: string.Join(", ", children.Select(child => JsonScalar.String(child, "name", "Track"))),
                    confirmLabel: LocaleService.Get("PARTICLE_DELETE_WITH_CHILDREN")) ||
                document.Revision != revision)
                return;
            foreach (JsonObject child in children)
                tracks.Remove(child);
        }
        tracks.Remove(current);
        commit(index);
    }

    private void addSubEmitter(StackPanel panel, JsonObject owner)
    {
        JsonObject? sub = owner["subEmitter"] as JsonObject;
        JsonObject[] parents = tracks.OfType<JsonObject>().Where(item => !ReferenceEquals(item, owner) &&
            item["subEmitter"] is null && item["ribbon"] is null && JsonScalar.String(item, "name", "Track").Length > 0).ToArray();
        string[] names = parents.Select(item => JsonScalar.String(item, "name", "Track")).ToArray();
        CheckBox enabled = new()
        {
            Content = LocaleService.Get("PARTICLE_SUB_EMITTER_ENABLED"), IsChecked = sub is not null,
            IsEnabled = sub is not null || parents.Length > 0 && ParticleAssetSchema.UsesEmission(owner) && childTracks(owner).Length == 0,
        };
        panel.Children.Add(enabled);
        enabled.IsCheckedChanged += (_, _) =>
        {
            if (enabled.IsChecked == true)
                owner["subEmitter"] = new JsonObject { ["sourceTrack"] = names[0], ["event"] = "death", ["count"] = 1 };
            else
                owner.Remove("subEmitter");
            commitFields(owner, "subEmitter");
            buildProperties();
        };
        if (sub is null)
        {
            panel.Children.Add(hint("PARTICLE_SUB_EMITTER_HINT"));
            return;
        }
        ComboBox source = new()
        {
            ItemsSource = names, SelectedIndex = Array.IndexOf(names, JsonScalar.String(sub, "sourceTrack", string.Empty)),
            HorizontalAlignment = HorizontalAlignment.Stretch,
        };
        field(panel, "sourceTrack", source);
        addChoice(panel, sub, "event", ParticleAssetSchema.SubEmitterEvents);
        NumericUpDown count = numeric(JsonScalar.Number(sub, "count", 1), 1, ParticleAssetSchema.MaximumSubEmitterCount, 1);
        HistoryMergeBehavior.Attach(count, gameData);
        field(panel, "count", count);
        TextBlock capacity = hint("PARTICLE_SUB_CAPACITY");
        panel.Children.Add(capacity);
        panel.Children.Add(hint("PARTICLE_SUB_SLOT_HINT"));
        bool selecting = false;
        void updateCapacity()
        {
            if (source.SelectedIndex < 0)
                return;
            int slots = (int)JsonScalar.Number(parents[source.SelectedIndex]["capacity"], 1024);
            count.Maximum = Math.Clamp(ParticleAssetSchema.MaximumCapacity / Math.Max(1, slots), 1, ParticleAssetSchema.MaximumSubEmitterCount);
            if (count.Value > count.Maximum)
                count.Value = count.Maximum;
            int particles = slots * (int)(count.Value ?? 1);
            double kibibytes = particles * 192.0 / 1024;
            capacity.Text = LocaleService.Get("PARTICLE_SUB_CAPACITY")
                .Replace("{count}", particles.ToString("N0"))
                .Replace("{size}", kibibytes < 1024 ? $"{kibibytes:N2} KiB" : $"{kibibytes / 1024:N2} MiB");
        }
        source.SelectionChanged += (_, _) =>
        {
            if (source.SelectedIndex < 0)
                return;
            selecting = true;
            sub["sourceTrack"] = names[source.SelectedIndex];
            updateCapacity();
            selecting = false;
            commitFields(sub, "sourceTrack", "count");
        };
        count.ValueChanged += (_, _) =>
        {
            if (count.Value is not decimal value)
                return;
            sub["count"] = (int)value;
            if (!selecting)
            {
                updateCapacity();
                commitFields(sub, "count");
            }
        };
        updateCapacity();
    }
}
