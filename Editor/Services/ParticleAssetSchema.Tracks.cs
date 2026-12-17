using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public static partial class ParticleAssetSchema
{
    internal const int MaximumRibbonPoints = 4096;
    internal static readonly string[] RibbonModes = ["arc", "trail"];
    internal static readonly string[] RibbonUvModes = ["stretch", "repeat"];

    private static void validateRibbon(JsonObject track, string path, ICollection<string> errors)
    {
        if (!track.TryGetPropertyValue("ribbon", out JsonNode? node))
            return;
        path += ".ribbon";
        if (node is not JsonObject ribbon)
        {
            errors.Add(path + " must be an object");
            return;
        }
        if (track.ContainsKey("subEmitter") || JsonScalar.Bool(track["prewarm"], false)
            || JsonScalar.String(track["mode"]) == "resident")
            errors.Add(path + " cannot use sub-emission, prewarming or resident mode");
        validateChoice(ribbon, "type", RibbonModes, path, errors);
        validateChoice(ribbon, "uvMode", RibbonUvModes, path, errors);
        validateNumber(ribbon, "maxPoints", 64, 2, MaximumRibbonPoints, true, path, errors);
        validateNumber(ribbon, "softness", 0.2, 0, 0.5, false, path, errors);
        foreach (string property in new[] { "radius", "width", "tailTime", "maxInterval", "repeatLength", "distortionWidth" })
            validateNumber(ribbon, property, 1, 0, float.MaxValue, false, path, errors, true);
        foreach (string property in new[] { "minDistance", "breakDistance" })
            validateNumber(ribbon, property, 0, 0, float.MaxValue, false, path, errors);
        foreach (string property in new[] { "startAngle", "endAngle" })
            validateNumber(ribbon, property, 0, -float.MaxValue, float.MaxValue, false, path, errors);
        foreach (string property in new[] { "innerColour", "outerColour" })
        {
            if (!ribbon.TryGetPropertyValue(property, out JsonNode? colour))
                continue;
            if (colour is not JsonArray components || components.Count != 4)
                errors.Add(path + "." + property + " must contain four RGBA components");
            else if (components.Any(component => !JsonScalar.TryGetFiniteNumber(component, out double value) || value is < 0 or > 255))
                errors.Add(path + "." + property + " must use RGBA components in [0,255]");
        }
    }

    private static void validateSoundTracks(JsonObject asset, string path, ICollection<string> errors)
    {
        if (!asset.TryGetPropertyValue("soundTracks", out JsonNode? node))
            return;
        path += ".soundTracks";
        if (node is not JsonArray sounds)
        {
            errors.Add(path + " must be an array");
            return;
        }
        HashSet<string> names = new(StringComparer.Ordinal);
        bool hasVisual = false;
        if (asset["tracks"] is JsonArray visuals)
            foreach (JsonObject track in visuals.OfType<JsonObject>())
            {
                names.Add(JsonScalar.String(track["name"], "Track"));
                hasVisual |= JsonScalar.Bool(track["enabled"], true) && track["subEmitter"] is null;
            }
        for (int index = 0; index < sounds.Count; index++)
        {
            string entry = $"{path}[{index}]";
            if (sounds[index] is not JsonObject sound)
            {
                errors.Add(entry + " must be an object");
                continue;
            }
            string name = JsonScalar.String(sound["name"], "");
            if (string.IsNullOrWhiteSpace(name) || !names.Add(name))
                errors.Add(entry + ".name must be a unique non-empty string");
            validateFields(sound, new JsonObject { ["enabled"] = true }, entry, errors);
            validateNumber(sound, "loopPeriod", 0, 0, float.MaxValue, false, entry, errors);
            float period = (float)JsonScalar.Number(sound["loopPeriod"]);
            if (period is > 0 and < 0.001f)
                errors.Add(entry + ".loopPeriod must be zero or at least 0.001 seconds");
            if (!sound.TryGetPropertyValue("events", out JsonNode? entries))
                continue;
            if (entries is not JsonArray events)
            {
                errors.Add(entry + ".events must be an array");
                continue;
            }
            if (!hasVisual && events.Count > 0 && JsonScalar.Bool(sound["enabled"], true))
                errors.Add($"{entry} '{name}' has events and requires an enabled non-child visual track");
            for (int number = 0; number < events.Count; number++)
            {
                string eventPath = $"{entry}.events[{number}]";
                if (events[number] is not JsonObject item)
                {
                    errors.Add(eventPath + " must be an object");
                    continue;
                }
                validateNumber(item, "time", 0, 0, float.MaxValue, false, eventPath, errors);
                if (period > 0 && (float)JsonScalar.Number(item["time"]) >= period)
                    errors.Add(eventPath + ".time must be less than loopPeriod");
                string file = JsonScalar.String(item["asset"], "");
                if (!GameAssetPath.IsCanonical(file) || !MediaFileTypes.IsAudio(file))
                    errors.Add(eventPath + ".asset must be a canonical /Game/Assets/ audio path");
            }
        }
    }
}
