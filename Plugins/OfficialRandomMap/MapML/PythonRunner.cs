using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Plugins.OfficialRandomMap.MapML;

internal sealed record PythonSettings(bool Introduced, string Interpreter)
{
    private static string file(string root) => Path.Combine(root, "python.json");

    public static PythonSettings Read(string root)
    {
        if (File.Exists(file(root)))
        {
            try
            {
                PythonSettings? settings = JsonSerializer.Deserialize<PythonSettings>(File.ReadAllText(file(root)));
                if (settings is not null)
                    return settings;
            }
            catch (Exception e) when (e is JsonException or IOException or UnauthorizedAccessException)
            {
                return new(false, "");
            }
        }
        return new(false, "");
    }

    public void Save(string root)
    {
        Directory.CreateDirectory(root);
        string temp = Path.Combine(root, Path.GetRandomFileName());
        try
        {
            File.WriteAllText(temp, JsonSerializer.Serialize(this));
            File.Move(temp, file(root), true);
        }
        finally
        {
            File.Delete(temp);
        }
    }

    public static string Detect()
    {
        string[] names = OperatingSystem.IsWindows() ? ["python.exe", "py.exe"] : ["python3", "python"];
        foreach (string folder in (Environment.GetEnvironmentVariable("PATH") ?? "").Split(Path.PathSeparator))
        {
            if (!Path.IsPathFullyQualified(folder) || folder.EndsWith("WindowsApps", StringComparison.OrdinalIgnoreCase))
                continue;
            foreach (string name in names)
            {
                string path = Path.Combine(folder, name);
                if (File.Exists(path))
                    return path;
            }
        }
        return "";
    }
}

internal sealed class PythonRunner(string pluginDirectory, string interpreter)
{
    private async Task<string> executeAsync(
        IEnumerable<string> arguments, string? input, CancellationToken token, int minutes = 3)
    {
        if (!Path.IsPathFullyQualified(interpreter) || !File.Exists(interpreter))
            throw new FileNotFoundException("Select a local Python interpreter.");
        ProcessStartInfo info = new(interpreter)
        {
            UseShellExecute = false,
            CreateNoWindow = true,
            WorkingDirectory = pluginDirectory,
            RedirectStandardInput = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            StandardOutputEncoding = Encoding.UTF8,
            StandardErrorEncoding = Encoding.UTF8,
            StandardInputEncoding = new UTF8Encoding(false),
        };
        foreach (string argument in new[] { "-I", "-B", "-X", "utf8" }.Concat(arguments))
            info.ArgumentList.Add(argument);
        using CancellationTokenSource timeout = CancellationTokenSource.CreateLinkedTokenSource(token);
        timeout.CancelAfter(TimeSpan.FromMinutes(minutes));
        using Process process = Process.Start(info) ?? throw new IOException("Python did not start.");
        using CancellationTokenRegistration stop = timeout.Token.Register(() =>
        {
            try
            {
                if (!process.HasExited)
                    process.Kill(true);
            }
            catch (Exception e) when (e is InvalidOperationException or System.Runtime.InteropServices.ExternalException)
            {
            }
        });
        Task<string> output = process.StandardOutput.ReadToEndAsync();
        Task<string> errors = process.StandardError.ReadToEndAsync();
        if (input is not null)
            await process.StandardInput.WriteLineAsync(input);
        process.StandardInput.Close();
        await process.WaitForExitAsync();
        string result = await output;
        string error = (await errors).Trim();
        token.ThrowIfCancellationRequested();
        if (timeout.IsCancellationRequested)
            throw new TimeoutException("Python timed out.");
        if (process.ExitCode != 0 && (input is null || !result.TrimStart().StartsWith('{')))
            throw new IOException(error.Length == 0 ? $"Python exited with code {process.ExitCode}."
                : error[^Math.Min(error.Length, 500)..]);
        return result;
    }

    private async Task<JsonObject> invokeAsync(object request, CancellationToken token)
    {
        string package = Path.Combine(pluginDirectory, "Inference.pyz");
        string entry = File.Exists(package) ? package : Path.Combine(pluginDirectory, "Inference");
        if (!File.Exists(package) && !File.Exists(Path.Combine(entry, "__main__.py")))
            throw new FileNotFoundException("The MapML inference program is missing.");
        string result = await executeAsync([entry], JsonSerializer.Serialize(request), token);
        return JsonNode.Parse(result) as JsonObject ?? throw new InvalidDataException("Invalid Python response.");
    }

    public Task<JsonObject> ProbeAsync(CancellationToken token) =>
        invokeAsync(new { operation = "probe" }, token);

    public async Task<JsonObject> RunAsync(object request, CancellationToken token)
    {
        JsonObject result = await invokeAsync(request, token);
        if (result["success"]?.GetValue<bool>() != true)
            throw new InvalidDataException(result["error"]?.ToString() ?? "MapML inference failed.");
        return result;
    }

    public Task ValidateAsync(string runs, CancellationToken token) =>
        RunAsync(new { operation = "validate", runs }, token);

    public async Task<string> InstallAsync(string data, CancellationToken token)
    {
        string folder = Path.Combine(data, "environments", Guid.NewGuid().ToString("N"));
        string path = OperatingSystem.IsWindows()
            ? Path.Combine(folder, "Scripts", "python.exe")
            : Path.Combine(folder, "bin", "python");
        bool complete = false;
        Directory.CreateDirectory(folder);
        try
        {
            await executeAsync(["-m", "venv", folder], null, token);
            PythonRunner isolated = new(pluginDirectory, path);
            await isolated.executeAsync(
                ["-m", "pip", "install", "--disable-pip-version-check", "--no-input", "--only-binary=:all:",
                    "numpy", "torch"], null, token, 30);
            await isolated.RunAsync(new { operation = "probe" }, token);
            complete = true;
            return path;
        }
        finally
        {
            if (!complete && Directory.Exists(folder))
                Directory.Delete(folder, true);
        }
    }
}
