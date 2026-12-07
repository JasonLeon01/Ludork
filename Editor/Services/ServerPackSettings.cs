using System.Text;

namespace Ludork.Services;

internal sealed record ServerPackSettings(string Project, string Key, string Password)
{
    public string? GetValidationError()
    {
        if (!ProjectNameValidation.IsValidServerProjectName(Project))
            return "LUDORK_SERVER_PROJECT_NAME_INVALID";
        if (LudorkServerSettings.GetKeyValidationError(Key) is string error)
            return error;
        if (Password.Length == 0 || Encoding.UTF8.GetByteCount(Password) > 4096)
            return "PACK_SERVER_PASSWORD_INVALID";
        foreach (char character in Password)
            if (character < 32 || character == 127)
                return "PACK_SERVER_PASSWORD_INVALID";
        return null;
    }

    public override string ToString() => nameof(ServerPackSettings) + " { Redacted }";
}
