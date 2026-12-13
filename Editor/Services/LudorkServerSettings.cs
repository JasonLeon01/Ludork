using System;

namespace Ludork.Services;

public sealed record LudorkServerSettings(bool Enabled, string Url, string Key)
{
    public static LudorkServerSettings Disabled { get; } = new(false, string.Empty, string.Empty);

    public string? GetValidationError()
    {
        if (!Enabled)
            return null;
        const string urlError = "LUDORK_SERVER_URL_INVALID";
        if (string.IsNullOrEmpty(Url)
            || !Uri.TryCreate(Url, UriKind.Absolute, out Uri? uri)
            || (uri.Scheme != "http" && uri.Scheme != "https")
            || uri.Host.Length == 0
            || uri.Port == 0
            || Url.IndexOfAny(['@', '\\', '?', '#']) >= 0)
        {
            return urlError;
        }
        foreach (char character in Url)
        {
            if (char.IsWhiteSpace(character) || char.IsControl(character))
                return urlError;
        }
        ReadOnlySpan<char> authority = Url.AsSpan(uri.Scheme.Length + 3);
        if (authority.EndsWith("/"))
            authority = authority[..^1];
        if (authority.Contains('/') || authority.EndsWith(":"))
            return urlError;
        return GetKeyValidationError(Key);
    }

    internal static string? GetKeyValidationError(string key)
    {
        if (string.IsNullOrEmpty(key) || key.Length > 4096)
            return "LUDORK_SERVER_KEY_REQUIRED";
        foreach (char character in key)
        {
            if (character is < '!' or > '~')
                return "LUDORK_SERVER_KEY_REQUIRED";
        }
        return null;
    }

    public override string ToString() => nameof(LudorkServerSettings) + " { Redacted }";
}
