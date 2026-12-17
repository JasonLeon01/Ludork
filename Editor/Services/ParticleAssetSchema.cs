using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public static partial class ParticleAssetSchema
{
    internal const int MaximumCapacity = 1000000;
    internal const int MaximumSubEmitterCount = 8;
    internal static readonly string[] SubEmitterEvents = ["death", "birth"];
    internal const int MaximumForceFields = 8;
    internal const int MaximumNoiseFields = 2;
    internal static readonly string[] ForceTypes = ["attraction", "vortex", "noise", "curl", "sine"];
    internal static readonly string[] Blends = ["alpha", "add", "premultiplied", "multiply", "screen"];
    internal static readonly string[] Alignments = ["free", "velocityX", "velocityY"];
    internal static readonly string[] FrameModes = ["rate", "lifetime"];
    internal static readonly string[] ColourModes = ["channels", "gradient", "randomGradient"];
    internal static readonly string[] TargetSpaces = ["emitter", "world"];
    internal static readonly string[] DistortionTypes = ["directional", "radial", "noise", "texture"];
    private static readonly string[] SpriteChannels = ["speed", "sizeX", "sizeY", "rotation", "drag", "distortion"];
    private static readonly string[] ArcChannels = ["progress", "width", "distortion"];
    private static readonly string[] TrailChannels = ["width", "distortion"];
    internal static readonly string[] ColourChannels = ["red", "green", "blue", "alpha"];
    internal static readonly string[] GradientChannels = ["gradient", "gradientMin", "gradientMax"];
    private static readonly string[] ColourMaxChannels = ColourChannels.Select(key => key + "Max").ToArray();

    internal static bool IsTrail(JsonObject track) =>
        track["ribbon"] is JsonObject ribbon && JsonScalar.String(ribbon["type"]) == "trail";

    internal static string[] MotionChannels(JsonObject track) =>
        track["ribbon"] is null ? SpriteChannels : IsTrail(track) ? TrailChannels : ArcChannels;

    internal static string CurveType(string channel) => GradientChannels.Contains(channel) ? "vector4Curve" : "curve";

    internal static bool IsColourCurve(string channel, string colourMode) =>
        colourMode switch
        {
            "gradient" => channel == "gradient",
            "randomGradient" => channel is "gradientMin" or "gradientMax",
            _ => ColourChannels.Contains(channel) || ColourMaxChannels.Contains(channel),
        };

    internal static bool IsNoise(string type) => type is "noise" or "curl";

    internal static bool UsesDistortion(JsonObject track) => track["distortion"] is JsonObject settings &&
        JsonScalar.Bool(settings["enabled"], false);

    internal static JsonObject? ActiveDistortionTexture(JsonObject track) =>
        UsesDistortion(track) && track["distortion"] is JsonObject settings && JsonScalar.String(settings["type"]) == "texture"
            ? settings : null;

    public static JsonObject CreateTrack(string name)
    {
        return new JsonObject
        {
            ["name"] = name, ["enabled"] = true, ["mode"] = "emission", ["duration"] = 2,
            ["delay"] = 0, ["loop"] = true, ["prewarm"] = false, ["capacity"] = 1024,
            ["count"] = 32, ["rate"] = 30, ["distanceRate"] = 0, ["bursts"] = new JsonArray(),
            ["shape"] = "point", ["extent"] = Array(32, 32), ["radius"] = 16, ["innerRadius"] = 8,
            ["direction"] = -90, ["spread"] = 30, ["lifetime"] = Array(1, 2), ["speed"] = Array(20, 40),
            ["sizeMin"] = Array(8, 8), ["sizeMax"] = Array(16, 16), ["rotation"] = Array(0, 360),
            ["angularVelocity"] = Array(0, 0), ["colourMin"] = Array(255, 255, 255, 255),
            ["colourMax"] = Array(255, 255, 255, 255), ["gravity"] = Array(0, 0),
            ["radialAcceleration"] = 0, ["tangentialAcceleration"] = 0, ["damping"] = 0,
            ["texture"] = "", ["textureRect"] = Array(0, 0, 0, 0), ["columns"] = 1, ["rows"] = 1,
            ["frameCount"] = 1, ["frameRate"] = 0, ["randomStartFrame"] = false, ["frameLoop"] = true,
            ["frameMode"] = "rate", ["frameBlend"] = false, ["colourMode"] = "channels",
            ["alignment"] = "free", ["stretchFactor"] = 0, ["maxStretch"] = 0, ["sortOrder"] = 0,
            ["forceFields"] = new JsonArray(),
            ["colourParameter"] = "", ["sizeParameter"] = "", ["emissionParameter"] = "",
            ["space"] = "local", ["scaleMode"] = "hierarchy", ["blend"] = "alpha",
            ["offset"] = Array(0, 0), ["rotationOffset"] = 0, ["scale"] = Array(1, 1),
            ["curves"] = new JsonObject(),
        };
    }

    public static JsonObject CreateCurve(string channel)
    {
        string type = CurveType(channel);
        double value = CurveDefault(channel);
        int components = type == "vector4Curve" ? 4 : 1;
        return new JsonObject
        {
            ["type"] = type,
            ["defaultValue"] = AssetDataService.createCurveValue(components, value),
            ["preInfinity"] = "constant", ["postInfinity"] = "constant",
            ["keys"] = new JsonArray(Key(0, value, components), Key(1, channel == "progress" ? 1 : value, components)),
        };
    }

    internal static double CurveDefault(string channel) => channel is "rotation" or "drag" or "progress" ? 0 : 1;

    public static JsonArray Array(params double[] values)
    {
        JsonArray result = new();
        foreach (double value in values)
            result.Add(value);
        return result;
    }

    public static JsonObject Key(double time, double value, int components = 1)
        => AssetDataService.createCurveKey(time, AssetDataService.createCurveValue(components, value));

    public static IReadOnlyList<string> Validate(JsonObject asset, string key)
    {
        List<string> errors = [];
        string root = "Particles/" + key;
        validateChoice(asset, "type", ["particle"], root, errors);
        validateNumber(asset, "simulationRate", 60, 1, 240, true, root, errors);
        validateNumber(asset, "seed", 1, 0, 16777215, true, root, errors);
        validateTimeTags(asset, root, errors);
        validateSoundTracks(asset, root, errors);
        if (!asset.ContainsKey("tracks"))
            return errors;
        if (asset["tracks"] is not JsonArray tracks)
        {
            errors.Add(root + ".tracks must be an array");
            return errors;
        }
        Dictionary<string, JsonObject> names = new(StringComparer.Ordinal);
        JsonObject defaults = CreateTrack("Track");
        for (int index = 0; index < tracks.Count; index++)
        {
            string path = root + $".tracks[{index}]";
            if (tracks[index] is not JsonObject track)
            {
                errors.Add(path + " must be an object");
                continue;
            }
            validateFields(track, defaults, path, errors);
            string name = track["name"] is JsonValue nameValue && nameValue.TryGetValue<string>(out string? parsedName) ? parsedName : "Track";
            if (!names.TryAdd(name, track))
                errors.Add(path + ".name duplicates another track");
            validateTexture(track, path, false, errors);
            validateDistortion(track, path, errors);
            validateRibbon(track, path, errors);
            validateChoice(track, "mode", ["emission", "resident"], path, errors);
            validateChoice(track, "space", ["local", "world"], path, errors);
            validateChoice(track, "blend", Blends, path, errors);
            validateChoice(track, "alignment", Alignments, path, errors);
            validateChoice(track, "frameMode", FrameModes, path, errors);
            validateChoice(track, "colourMode", ColourModes, path, errors);
            validateNumber(track, "sortOrder", 0, int.MinValue, int.MaxValue, true, path, errors);
            validateChoice(track, "scaleMode", ["hierarchy", "local", "shape"], path, errors);
            validateChoice(track, "shape", ["point", "line", "rectangle", "disk", "ring"], path, errors);
            foreach (string range in new[] { "lifetime", "speed", "rotation", "angularVelocity" })
            {
                if (component(track, defaults, range, 0) > component(track, defaults, range, 1))
                    errors.Add(path + "." + range + " minimum exceeds maximum");
            }
            if (component(track, defaults, "lifetime", 0) <= 0)
                errors.Add(path + ".lifetime must be positive");
            for (int axis = 0; axis < 2; axis++)
            {
                if (component(track, defaults, "sizeMin", axis) < 0
                    || component(track, defaults, "sizeMin", axis) > component(track, defaults, "sizeMax", axis))
                    errors.Add(path + ".sizeMin/sizeMax contains an invalid range");
                if (component(track, defaults, "extent", axis) < 0)
                    errors.Add(path + ".extent must be nonnegative");
            }
            for (int channel = 0; channel < 4; channel++)
            {
                double minimum = component(track, defaults, "colourMin", channel);
                double maximum = component(track, defaults, "colourMax", channel);
                if (minimum < 0 || maximum > 255 || minimum > maximum)
                    errors.Add(path + ".colourMin/colourMax must be ordered within [0,255]");
                double rectangle = component(track, defaults, "textureRect", channel);
                if (rectangle < 0 || rectangle > int.MaxValue || rectangle != Math.Truncate(rectangle))
                    errors.Add(path + ".textureRect must contain nonnegative integers within the native int range");
            }
            if ((component(track, defaults, "textureRect", 2) == 0) != (component(track, defaults, "textureRect", 3) == 0))
                errors.Add(path + ".textureRect width and height must both be zero or both be positive");
            validateNumber(track, "capacity", 1024, 1, MaximumCapacity, true, path, errors);
            validateNumber(track, "count", Math.Min(32, JsonScalar.Number(track["capacity"], 1024)), 0,
                JsonScalar.Number(track["capacity"], 1024), true, path, errors);
            validateNumber(track, "duration", 2, 0, float.MaxValue, false, path, errors, true);
            validateNumber(track, "columns", 1, 1, 4096, true, path, errors);
            validateNumber(track, "rows", 1, 1, 4096, true, path, errors);
            validateNumber(track, "frameCount", 1, 1, JsonScalar.Number(track["columns"], 1) * JsonScalar.Number(track["rows"], 1), true, path, errors);
            foreach (string property in new[] { "delay", "rate", "distanceRate", "radius", "innerRadius", "spread", "damping", "frameRate", "stretchFactor", "maxStretch" })
                validateNumber(track, property, JsonScalar.Number(defaults[property]), 0, float.MaxValue, false, path, errors);
            if (track["shape"] is JsonValue shape && shape.TryGetValue<string>(out string? shapeName) && shapeName == "ring"
                && (float)JsonScalar.Number(track["innerRadius"], 8) > (float)JsonScalar.Number(track["radius"], 16))
                errors.Add(path + ".innerRadius exceeds ring radius");
            if (track["ribbon"] is null)
                validateBursts(track, path, errors);
            validateForceFields(track, path, errors);
            validateCurves(track, path, errors);
        }
        validateSubEmitters(tracks, names, root, errors);
        CollectParameters(tracks, root, errors);
        return errors;
    }

    private static void validateFields(JsonObject owner, JsonObject defaults, string path, ICollection<string> errors)
    {
        foreach (KeyValuePair<string, JsonNode?> field in defaults)
        {
            if (!owner.TryGetPropertyValue(field.Key, out JsonNode? value))
                continue;
            if (field.Value is JsonValue scalar)
            {
                if (scalar.TryGetValue<string>(out _))
                {
                    if (value is not JsonValue text || !text.TryGetValue<string>(out _))
                        errors.Add(path + "." + field.Key + " must be a string");
                }
                else if (scalar.TryGetValue<bool>(out _))
                {
                    if (value is not JsonValue flag || !flag.TryGetValue<bool>(out _))
                        errors.Add(path + "." + field.Key + " must be a boolean");
                }
                else
                    validateNumber(owner, field.Key, JsonScalar.Number(field.Value), -float.MaxValue, float.MaxValue, false, path, errors);
            }
            else if (field.Value is JsonArray expected && field.Key is not "bursts" and not "keys" and not "forceFields"
                && (value is not JsonArray vector || vector.Count != expected.Count
                    || vector.Any(item => !double.IsFinite(JsonScalar.Number(item, double.NaN)) || Math.Abs(JsonScalar.Number(item)) > float.MaxValue)))
                errors.Add(path + "." + field.Key + " has invalid components");
        }
    }

    private static void validateTexture(JsonObject owner, string path, bool required, ICollection<string> errors)
    {
        string texture = JsonScalar.String(owner["texture"], "");
        if ((required || texture.Length > 0) && !GameAssetPath.IsCanonical(texture))
            errors.Add(path + ".texture must use a canonical /Game/Assets/ path");
        else if (texture.Length > 0 && !MediaFileTypes.IsParticleTexture(texture))
            errors.Add($"{path}.texture must match {string.Join(", ", MediaFileTypes.ParticleTexturePatterns)}. Invalid path '{texture}'.");
    }

    private static void validateDistortion(JsonObject track, string path, ICollection<string> errors)
    {
        if (!track.TryGetPropertyValue("distortion", out JsonNode? node))
            return;
        path += ".distortion";
        if (node is not JsonObject settings)
        {
            errors.Add(path + " must be an object");
            return;
        }
        JsonObject defaults = new()
        {
            ["enabled"] = false, ["strength"] = 4, ["axisScale"] = Array(1, 1), ["followRotation"] = true,
            ["distortionOnly"] = false, ["strengthParameter"] = "", ["texture"] = "", ["noiseSpeed"] = 1,
        };
        validateFields(settings, defaults, path, errors);
        validateChoice(settings, "type", DistortionTypes, path, errors);
        validateNumber(settings, "noiseScale", 2, 0, float.MaxValue, false, path, errors, true);
        validateTexture(settings, path, ActiveDistortionTexture(track) is not null, errors);
    }

    private static void validateForceFields(JsonObject track, string path, ICollection<string> errors)
    {
        if (!track.TryGetPropertyValue("forceFields", out JsonNode? fields))
            return;
        if (fields is not JsonArray entries || entries.Count > MaximumForceFields)
        {
            errors.Add(path + $".forceFields must be an array with at most {MaximumForceFields} entries");
            return;
        }
        JsonObject defaults = new()
        {
            ["enabled"] = true, ["centre"] = Array(0, 0), ["targetParameter"] = "",
            ["radius"] = 0, ["falloff"] = 1, ["strength"] = 0, ["noiseScale"] = 64, ["noiseSpeed"] = 1,
            ["direction"] = 0, ["amplitude"] = 0, ["frequency"] = 1, ["phase"] = 0, ["randomPhase"] = false,
        };
        int noiseCount = 0;
        for (int index = 0; index < entries.Count; index++)
        {
            string entry = path + $".forceFields[{index}]";
            if (entries[index] is not JsonObject field)
            {
                errors.Add(entry + " must be an object");
                continue;
            }
            validateFields(field, defaults, entry, errors);
            validateChoice(field, "type", ForceTypes, entry, errors);
            validateChoice(field, "targetSpace", TargetSpaces, entry, errors);
            foreach (string property in new[] { "radius", "falloff", "amplitude", "frequency", "noiseScale" })
                validateNumber(field, property, JsonScalar.Number(defaults[property]), 0, float.MaxValue,
                    false, entry, errors, property == "noiseScale");
            if (IsNoise(JsonScalar.String(field["type"], "attraction")))
                noiseCount++;
        }
        if (noiseCount > MaximumNoiseFields)
            errors.Add(path + $".forceFields allows at most {MaximumNoiseFields} noise and curl fields combined");
    }

    private static double component(JsonObject owner, JsonObject defaults, string property, int index)
    {
        JsonNode? value = owner.ContainsKey(property) ? owner[property] : defaults[property];
        return value is JsonArray vector && index < vector.Count ? (float)JsonScalar.Number(vector[index], double.NaN) : double.NaN;
    }

    private static void validateChoice(JsonObject owner, string property, string[] choices, string path, ICollection<string> errors)
    {
        if (owner.TryGetPropertyValue(property, out JsonNode? value)
            && (value is not JsonValue scalar || !scalar.TryGetValue<string>(out string? choice) || !choices.Contains(choice, StringComparer.Ordinal)))
            errors.Add(path + "." + property + " must be one of: " + string.Join(", ", choices));
    }

    private static void validateTimeTags(JsonObject asset, string path, ICollection<string> errors)
    {
        if (!asset.TryGetPropertyValue("timeTags", out JsonNode? value))
            return;
        if (value is not JsonArray tags)
        {
            errors.Add(path + ".timeTags must be an array");
            return;
        }
        for (int index = 0; index < tags.Count; index++)
        {
            string entry = path + $".timeTags[{index}]";
            if (tags[index] is not JsonObject tag)
            {
                errors.Add(entry + " must be an object");
                continue;
            }
            if (string.IsNullOrWhiteSpace(JsonScalar.String(tag["tag"])))
                errors.Add(entry + ".tag must be a non-empty string");
            validateNumber(tag, "time", double.NaN, 0, float.MaxValue, false, entry, errors);
        }
    }

    private static void validateBursts(JsonObject track, string path, ICollection<string> errors)
    {
        if (!track.ContainsKey("bursts"))
            return;
        if (track["bursts"] is not JsonArray bursts)
        {
            errors.Add(path + ".bursts must be an array");
            return;
        }
        for (int index = 0; index < bursts.Count; index++)
        {
            string burstPath = path + $".bursts[{index}]";
            if (bursts[index] is not JsonObject burst)
            {
                errors.Add(burstPath + " must be an object");
                continue;
            }
            validateNumber(burst, "time", 0, 0, float.MaxValue, false, burstPath, errors);
            if ((float)JsonScalar.Number(burst["time"]) >= (float)JsonScalar.Number(track["duration"], 2))
                errors.Add(burstPath + ".time must be less than track duration");
            validateNumber(burst, "count", 0, 0, 1000000, true, burstPath, errors);
            validateNumber(burst, "cycles", 1, 1, 10000, true, burstPath, errors);
            validateNumber(burst, "interval", 0, 0, float.MaxValue, false, burstPath, errors, JsonScalar.Number(burst["cycles"], 1) > 1);
        }
    }

    private static void validateGradientValue(JsonObject owner, string property, string path, ICollection<string> errors)
    {
        if (owner[property] is JsonArray values && values.Any(value => (float)JsonScalar.Number(value) is < 0 or > 1))
            errors.Add(path + "." + property + " must use RGBA components in [0,1]");
    }

    private static void validateCurves(JsonObject track, string path, ICollection<string> errors)
    {
        if (!track.ContainsKey("curves"))
            return;
        if (track["curves"] is not JsonObject curves)
        {
            errors.Add(path + ".curves must be an object");
            return;
        }
        foreach (string channel in SpriteChannels.Union(ArcChannels).Concat(ColourChannels).Concat(ColourMaxChannels).Concat(GradientChannels))
        {
            if (!curves.TryGetPropertyValue(channel, out JsonNode? value))
                continue;
            if (value is JsonValue reference && reference.TryGetValue<string>(out _))
                continue;
            string curvePath = path + ".curves." + channel;
            if (value is not JsonObject curve)
            {
                errors.Add(curvePath + " must be a curve object or resource key");
                continue;
            }
            JsonObject defaults = CreateCurve(channel);
            validateFields(curve, defaults, curvePath, errors);
            validateChoice(curve, "type", [defaults["type"]!.GetValue<string>()], curvePath, errors);
            bool gradient = CurveType(channel) == "vector4Curve";
            if (gradient)
                validateGradientValue(curve, "defaultValue", curvePath, errors);
            if (!curve.ContainsKey("keys"))
                continue;
            if (curve["keys"] is not JsonArray keys)
            {
                errors.Add(curvePath + ".keys must be an array");
                continue;
            }
            for (int index = 0; index < keys.Count; index++)
            {
                string keyPath = curvePath + $".keys[{index}]";
                if (keys[index] is not JsonObject entry)
                {
                    errors.Add(keyPath + " must be an object");
                    continue;
                }
                validateFields(entry, (JsonObject)defaults["keys"]![0]!, keyPath, errors);
                if (gradient)
                    validateGradientValue(entry, "value", keyPath, errors);
                validateNumber(entry, "time", 0, 0, 1, false, keyPath, errors);
            }
        }
    }

    private static void validateNumber(JsonObject owner, string property, double fallback,
        double minimum, double maximum, bool integer, string path, ICollection<string> errors, bool exclusiveMinimum = false)
    {
        double value = owner.ContainsKey(property) ? JsonScalar.Number(owner[property], double.NaN) : fallback;
        if (!integer)
        {
            if (Math.Abs(value) > float.MaxValue)
                value = double.NaN;
            else
                value = (float)value;
        }
        if (!double.IsFinite(value) || value < minimum || value > maximum
            || exclusiveMinimum && value == minimum || integer && (value != Math.Truncate(value)
                || owner.ContainsKey(property) && !long.TryParse(owner[property]?.ToJsonString(), NumberStyles.AllowLeadingSign,
                    CultureInfo.InvariantCulture, out _)))
            errors.Add(path + "." + property + " is outside its supported range");
    }
}
