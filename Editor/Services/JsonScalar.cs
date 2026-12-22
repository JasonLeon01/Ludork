using System;
using System.Globalization;
using System.Diagnostics.CodeAnalysis;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal static class JsonScalar
{
    public static bool TryGetInt64(JsonNode? node, out long result)
    {
        result = 0;
        if (node is not JsonValue value)
            return false;
        if (value.TryGetValue(out result)) return true;
        else if (value.TryGetValue(out int integer)) result = integer;
        else if (value.TryGetValue(out uint unsigned)) result = unsigned;
        else if (value.TryGetValue(out ulong wide) && wide <= long.MaxValue) result = (long)wide;
        else if (value.TryGetValue(out short small)) result = small;
        else if (value.TryGetValue(out ushort unsignedSmall)) result = unsignedSmall;
        else if (value.TryGetValue(out byte octet)) result = octet;
        else if (value.TryGetValue(out sbyte signedOctet)) result = signedOctet;
        else return false;
        return true;
    }

    public static long Int64(JsonNode? node, long fallback = 0)
        => TryGetInt64(node, out long result) ? result : fallback;

    public static long Int64(JsonObject? obj, string key, long fallback = 0)
        => Int64(obj?[key], fallback);

    public static bool TryGetInt32(JsonNode? node, out int result)
    {
        if (TryGetInt64(node, out long number) && number is >= int.MinValue and <= int.MaxValue)
        {
            result = (int)number;
            return true;
        }
        result = 0;
        return false;
    }

    public static int Int32(JsonNode? node, int fallback = 0)
        => TryGetInt32(node, out int result) ? result : fallback;

    public static int Int32(JsonObject? obj, string key, int fallback = 0)
        => Int32(obj?[key], fallback);

    public static bool TryParseInt32(JsonNode? node, out int result)
        => TryGetInt32(node, out result)
            || node is JsonValue && int.TryParse(node.ToString(), NumberStyles.Integer, CultureInfo.InvariantCulture, out result);

    public static int ParseInt32(JsonNode? node, int fallback = 0)
        => TryParseInt32(node, out int result) ? result : fallback;

    public static bool TryGetNumber(JsonNode? node, out double result)
    {
        result = 0;
        if (node is not JsonValue value)
            return false;
        if (value.TryGetValue(out double real)) result = real;
        else if (value.TryGetValue(out float single)) result = single;
        else if (value.TryGetValue(out decimal precise)) result = (double)precise;
        else if (TryGetInt64(value, out long integer)) result = integer;
        else if (value.TryGetValue(out ulong wide)) result = wide;
        else return false;
        return true;
    }

    public static double Number(JsonNode? node, double fallback = 0)
        => TryGetNumber(node, out double result) ? result : fallback;

    public static double Number(JsonObject? obj, string key, double fallback = 0)
        => Number(obj?[key], fallback);

    public static bool TryGetFiniteNumber(JsonNode? node, out double result)
    {
        if (TryGetNumber(node, out result) && double.IsFinite(result))
            return true;
        result = 0;
        return false;
    }

    public static double FiniteNumber(JsonNode? node, double fallback = 0)
        => TryGetFiniteNumber(node, out double result) ? result : fallback;

    public static double FiniteNumber(JsonObject? obj, string key, double fallback = 0)
        => FiniteNumber(obj?[key], fallback);

    public static double NumberFromText(JsonNode? node, double fallback = 0)
        => TryGetNumber(node, out double result)
            || double.TryParse(String(node), NumberStyles.Float, CultureInfo.InvariantCulture, out result)
                ? result : fallback;

    public static bool TryGetIntegerFromText(JsonNode? node, out int result)
    {
        if (TryGetFiniteNumber(node, out double number))
        {
            result = (int)Math.Clamp(number, int.MinValue, int.MaxValue);
            return true;
        }
        return int.TryParse(String(node), NumberStyles.Integer, CultureInfo.InvariantCulture, out result);
    }

    public static int IntegerFromText(JsonNode? node, int fallback = 0)
        => TryGetIntegerFromText(node, out int result) ? result : fallback;

    public static decimal ToDecimal(double number, decimal fallback = 0)
    {
        if (!double.IsFinite(number))
            return fallback;
        if (number >= (double)decimal.MaxValue)
            return decimal.MaxValue;
        if (number <= (double)decimal.MinValue)
            return decimal.MinValue;
        return (decimal)number;
    }

    public static decimal Decimal(JsonNode? node, double fallback = 0)
        => ToDecimal(Number(node, fallback), ToDecimal(fallback));

    public static bool TryGetString(JsonNode? node, out string result)
    {
        if (node is JsonValue value && value.TryGetValue(out string? text) && text is not null)
        {
            result = text;
            return true;
        }
        result = string.Empty;
        return false;
    }

    [return: NotNullIfNotNull(nameof(fallback))]
    public static string? String(JsonNode? node, string? fallback = null)
        => TryGetString(node, out string text) ? text : fallback;

    [return: NotNullIfNotNull(nameof(fallback))]
    public static string? String(JsonObject? obj, string key, string? fallback)
        => String(obj?[key], fallback);

    public static bool TryGetBool(JsonNode? node, out bool result)
    {
        result = false;
        return node is JsonValue value && value.TryGetValue(out result);
    }

    public static bool Bool(JsonNode? node, bool fallback = false)
        => TryGetBool(node, out bool result) ? result : fallback;

    public static bool Bool(JsonObject? obj, string key, bool fallback = false)
        => Bool(obj?[key], fallback);

    public static string? ScalarType(JsonNode? node)
    {
        if (node is not JsonValue value)
            return null;
        if (value.TryGetValue(out bool _)) return "bool";
        if (value.TryGetValue(out string? _)) return "string";
        if (TryGetInt64(value, out _) || value.TryGetValue(out ulong _)) return "int";
        return TryGetNumber(node, out _) ? "float" : null;
    }
}
