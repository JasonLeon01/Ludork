using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public static partial class ParticleAssetSchema
{
    internal enum ParameterKind { Float, Vector2, Colour }

    internal sealed record Parameter(string Name, ParameterKind Kind, JsonNode Default)
    {
        internal List<string> Tracks { get; } = [];
    }

    internal static bool UsesEmission(JsonObject track) => track["subEmitter"] is null && track["ribbon"] is null &&
        JsonScalar.String(track["mode"], "emission") == "emission";

    internal static string? ResolveCurveReferences(JsonObject track, IReadOnlyDictionary<string, CurveSnapshot> curves,
        bool expandForPreview)
    {
        if (track["curves"] is not JsonObject channels)
            return null;
        string colourMode = JsonScalar.String(track["colourMode"], "channels");
        string[] motion = MotionChannels(track);
        foreach ((string channel, JsonNode? value) in channels.ToArray())
        {
            bool active = channel == "distortion" ? track["distortion"] is JsonObject
                : motion.Contains(channel) || IsColourCurve(channel, colourMode);
            if (!active)
            {
                if (expandForPreview)
                    channels.Remove(channel);
                continue;
            }
            if (JsonScalar.String(value) is not string key)
                continue;
            string expected = CurveType(channel);
            if (!curves.TryGetValue(key, out CurveSnapshot? curve) || curve.Type != expected)
            {
                string name = JsonScalar.String(track["name"], "Track");
                string actual = curve is null ? "not found" : curve.Type;
                return $"Particle track '{name}' expects {expected} at curves.{channel}. Reference '{key}' ({actual}).";
            }
            if (expandForPreview)
                channels[channel] = curve.ToJson();
        }
        return null;
    }

    internal static Dictionary<string, Parameter> CollectParameters(JsonArray tracks, string root = "", List<string>? errors = null)
    {
        Dictionary<string, Parameter> result = new(StringComparer.Ordinal);
        foreach (JsonObject track in tracks.OfType<JsonObject>())
        {
            string trackName = JsonScalar.String(track["name"], "Track");
            void bind(JsonObject owner, string key, ParameterKind kind)
            {
                string name = JsonScalar.String(owner[key], "");
                if (name.Length == 0)
                    return;
                if (!result.TryGetValue(name, out Parameter? parameter))
                {
                    JsonNode fallback = kind switch
                    {
                        ParameterKind.Colour => Array(255, 255, 255, 255),
                        ParameterKind.Vector2 => owner["centre"]?.DeepClone() ?? Array(0, 0),
                        _ => JsonValue.Create(1.0),
                    };
                    result[name] = parameter = new Parameter(name, kind, fallback);
                }
                else if (parameter.Kind != kind)
                    errors?.Add($"{root}.tracks[{track.GetElementIndex()}].{key} conflicts with parameter '{name}' of type {parameter.Kind}");
                if (!parameter.Tracks.Contains(trackName, StringComparer.Ordinal))
                    parameter.Tracks.Add(trackName);
            }

            bind(track, "colourParameter", ParameterKind.Colour);
            bind(track, "sizeParameter", ParameterKind.Float);
            if (UsesEmission(track))
                bind(track, "emissionParameter", ParameterKind.Float);
            if (UsesDistortion(track))
                bind(track["distortion"]!.AsObject(), "strengthParameter", ParameterKind.Float);
            if (track["ribbon"] is null && track["forceFields"] is JsonArray fields)
            {
                foreach (JsonObject field in fields.OfType<JsonObject>())
                    if (JsonScalar.String(field["type"], "attraction") is "attraction" or "vortex")
                        bind(field, "targetParameter", ParameterKind.Vector2);
            }
        }
        return result;
    }

    private static void validateSubEmitters(JsonArray tracks, Dictionary<string, JsonObject> names, string root, List<string> errors)
    {
        foreach (JsonObject track in tracks.OfType<JsonObject>())
        {
            if (!track.TryGetPropertyValue("subEmitter", out JsonNode? node))
                continue;
            string path = $"{root}.tracks[{track.GetElementIndex()}].subEmitter";
            if (node is not JsonObject sub)
            {
                errors.Add(path + " must be an object");
                continue;
            }
            if (JsonScalar.String(track["mode"], "emission") != "emission")
                errors.Add(path + " requires emission mode");
            if (!sub.ContainsKey("event"))
                errors.Add(path + ".event is required");
            validateChoice(sub, "event", SubEmitterEvents, path, errors);
            validateNumber(sub, "count", 1, 1, MaximumSubEmitterCount, true, path, errors);
            string source = JsonScalar.String(sub["sourceTrack"], "");
            if (source.Length == 0 || !names.TryGetValue(source, out JsonObject? parent) ||
                ReferenceEquals(track, parent) || parent.ContainsKey("subEmitter") || parent.ContainsKey("ribbon"))
                errors.Add(path + ".sourceTrack must refer to another non-child sprite track");
            else if (JsonScalar.Number(parent["capacity"], 1024) * JsonScalar.Number(sub["count"], 1) > MaximumCapacity)
                errors.Add(path + $".count times source capacity must not exceed {MaximumCapacity}");
        }
    }
}
