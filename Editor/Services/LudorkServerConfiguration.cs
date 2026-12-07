using System.Diagnostics;

namespace Ludork.Services;

public static class LudorkServerConfiguration
{
    public static void ApplyPackEnvironment(ProcessStartInfo startInfo, LudorkServerSettings settings)
    {
        startInfo.Environment["LUDORK_SERVER_ENABLED"] = settings.Enabled ? "1" : "0";
        if (settings.Enabled)
        {
            startInfo.Environment["LUDORK_SERVER_URL"] = settings.Url;
            startInfo.Environment["LUDORK_SERVER_KEY"] = settings.Key;
        }
        else
        {
            startInfo.Environment.Remove("LUDORK_SERVER_URL");
            startInfo.Environment.Remove("LUDORK_SERVER_KEY");
        }
    }
}
