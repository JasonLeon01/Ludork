using System;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal sealed class TemporaryAndroidSigning
{
    private const string PasswordEnvironment = "LUDORK_TEMPORARY_KEYSTORE_PASSWORD";
    private const string KeystoreFile = "signing.p12";
    private DirectoryInfo? directory;

    public async Task<AndroidSigningOptions> GenerateAsync(CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        string? studio = AndroidStudioInstallation.FindPath();
        string keytool = OperatingSystem.IsWindows() ? "jbr/bin/keytool.exe" : "Contents/jbr/Contents/Home/bin/keytool";
        if (studio is null || !File.Exists(Path.Combine(studio, keytool)))
            throw new FileNotFoundException(keytool);

        directory = Directory.CreateTempSubdirectory("ludork-android-signing-");
        string keystore = Path.Combine(directory.FullName, KeystoreFile);
        string password = Convert.ToHexString(RandomNumberGenerator.GetBytes(32));
        const string alias = "ludork-temporary";
        ProcessStartInfo startInfo = ToolchainProcess.CreateStartInfo(Path.Combine(studio, keytool),
            ["-genkeypair", "-storetype", "PKCS12", "-keystore", keystore, "-alias", alias,
             "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000", "-dname", "CN=Ludork Temporary",
             "-storepass:env", PasswordEnvironment, "-noprompt"], directory.FullName);
        startInfo.Environment[PasswordEnvironment] = password;
        startInfo.RedirectStandardInput = true;
        ToolProcessResult result = await ToolProcessRunner.CaptureAsync(startInfo, cancellationToken, TimeSpan.FromSeconds(60));
        if (result.ExitCode != 0)
        {
            string diagnostic = (result.StandardError + Environment.NewLine + result.StandardOutput).Trim()
                .Replace(password, "[REDACTED]", StringComparison.Ordinal);
            throw new InvalidOperationException($"keytool ({result.ExitCode}) {diagnostic}".TrimEnd());
        }
        return new AndroidSigningOptions(keystore, alias, password, password);
    }

    public string? Cleanup()
    {
        if (directory is null)
            return null;
        try
        {
            File.Delete(Path.Combine(directory.FullName, KeystoreFile));
            directory.Delete();
            return null;
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            return string.Format(LocaleService.Get("PACK_ANDROID_TEMPORARY_SIGNING_CLEANUP_FAILED"),
                directory.FullName, exception.Message);
        }
    }
}
