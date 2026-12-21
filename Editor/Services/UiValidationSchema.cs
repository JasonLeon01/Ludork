using System.Collections.Generic;
using System.Text.Json;

namespace Ludork.Services;

internal sealed record UiValidationSchema(
    Dictionary<string, Dictionary<string, string>> Objects,
    Dictionary<string, HashSet<string>> Fields,
    Dictionary<string, UiValidationSchema.ValueRule> Types,
    Dictionary<string, string> Tracks,
    Dictionary<string, string> References,
    Dictionary<string, string> CurveTypes,
    Dictionary<string, double[]> Surface,
    Dictionary<string, double[]> Text,
    Dictionary<string, int> MaterialWidths,
    Dictionary<string, int> MinItems,
    Dictionary<string, string> RequiredIf,
    Dictionary<string, double[]> Ranges)
{
    internal sealed record ValueRule(string Kind, string[]? Values, string? Element, int? Length, bool Nullable = false);

    public static UiValidationSchema Current { get; } = JsonSerializer.Deserialize<UiValidationSchema>(
        RuntimeConstants.UiSchema, new JsonSerializerOptions { PropertyNameCaseInsensitive = true })!;
}
