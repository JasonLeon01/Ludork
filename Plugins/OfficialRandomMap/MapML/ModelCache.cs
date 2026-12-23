using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Http;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Plugins.OfficialRandomMap.MapML;

internal sealed record ModelRelease(string Tag, string Commit)
{
    public static int Patch(string? tag)
    {
        const string prefix = "v0.1.";
        if (tag is null || !tag.StartsWith(prefix, StringComparison.Ordinal))
            return -1;
        ReadOnlySpan<char> number = tag.AsSpan(prefix.Length);
        if (number.Length == 0 || number.Length > 1 && number[0] == '0'
            || number.ContainsAnyExceptInRange('0', '9'))
            return -1;
        return int.TryParse(number, out int patch) ? patch : -1;
    }

    public bool Valid => Patch(Tag) >= 0 && Commit is { Length: 40 } && Commit.All(Uri.IsHexDigit);
}

internal sealed class ModelCache(string dataDirectory)
{
    private const string Repository = "JasonLeon/Ludork-MapML";
    private const int MaxWeightBytes = 32 * 1024 * 1024;
    private static readonly HttpClient Client = new(new SocketsHttpHandler
    {
        ConnectCallback = connectAsync,
        PooledConnectionLifetime = TimeSpan.FromMinutes(5)
    }) { BaseAddress = new Uri("https://huggingface.co/") };
    internal static readonly string[] Groups = ["regular_11", "regular_13", "bigmap_11", "bigmap_13"];
    private readonly string root = Path.Combine(dataDirectory, "MapML");
    private string ActiveFile => Path.Combine(root, "active.json");

    private static async ValueTask<Stream> connectAsync(SocketsHttpConnectionContext context, CancellationToken token)
    {
        DnsEndPoint endpoint = context.DnsEndPoint;
        IPAddress[] addresses = await Dns.GetHostAddressesAsync(endpoint.Host, token);
        foreach (IPAddress address in addresses.OrderBy(a => a.AddressFamily != AddressFamily.InterNetwork))
        {
            using CancellationTokenSource timeout = CancellationTokenSource.CreateLinkedTokenSource(token);
            timeout.CancelAfter(TimeSpan.FromSeconds(4));
            Socket socket = new(address.AddressFamily, SocketType.Stream, ProtocolType.Tcp) { NoDelay = true };
            try
            {
                await socket.ConnectAsync(address, endpoint.Port, timeout.Token);
                return new NetworkStream(socket, ownsSocket: true);
            }
            catch (Exception e) when (e is System.Runtime.InteropServices.ExternalException or OperationCanceledException)
            {
                socket.Dispose();
                token.ThrowIfCancellationRequested();
            }
        }
        throw new HttpRequestException($"Could not connect to {endpoint.Host}.");
    }

    public string Runs(ModelRelease model) => Path.Combine(root, model.Tag, model.Commit, "Runs");

    internal static ModelRelease Latest(JsonArray tags)
    {
        return tags.OfType<JsonObject>()
            .Select(tag => new ModelRelease(tag["name"]?.ToString() ?? "", tag["targetCommit"]?.ToString() ?? ""))
            .Where(model => model.Valid)
            .MaxBy(model => ModelRelease.Patch(model.Tag))
            ?? throw new InvalidDataException("No compatible v0.1.x model was found.");
    }

    public static async Task<ModelRelease> CheckAsync(CancellationToken token)
    {
        using CancellationTokenSource timeout = CancellationTokenSource.CreateLinkedTokenSource(token);
        timeout.CancelAfter(TimeSpan.FromSeconds(12));
        string json = await Client.GetStringAsync($"api/models/{Repository}/refs", timeout.Token);
        return Latest(JsonNode.Parse(json)?["tags"] as JsonArray ?? []);
    }

    public static async Task<long> DownloadSizeAsync(ModelRelease model, CancellationToken token)
    {
        using CancellationTokenSource timeout = CancellationTokenSource.CreateLinkedTokenSource(token);
        timeout.CancelAfter(TimeSpan.FromSeconds(10));
        string json = await Client.GetStringAsync($"api/models/{Repository}/revision/{model.Commit}?blobs=true", timeout.Token);
        JsonArray files = JsonNode.Parse(json)?["siblings"] as JsonArray ?? [];
        return Groups.Sum(group => files.OfType<JsonObject>().FirstOrDefault(
            f => f["rfilename"]?.ToString() == $"Runs/{group}/best.pt")?["size"]?.GetValue<long>() ?? 0);
    }

    private static Dictionary<string, string> hashes(string content)
    {
        Dictionary<string, string> result = new(StringComparer.Ordinal);
        foreach (string line in content.Split('\n', StringSplitOptions.TrimEntries | StringSplitOptions.RemoveEmptyEntries))
        {
            string[] fields = line.Split(' ', 2, StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);
            if (fields.Length != 2 || fields[0].Length != 64 || !fields[0].All(Uri.IsHexDigit)
                || !result.TryAdd(fields[1], fields[0]))
                throw new InvalidDataException("Invalid SHA256SUMS.");
        }
        if (Groups.Any(g => !result.ContainsKey($"Runs/{g}/best.pt")))
            throw new InvalidDataException("The release is missing a model checksum.");
        return result;
    }

    private static async Task verifyAsync(string directory, CancellationToken token)
    {
        string sums = await File.ReadAllTextAsync(Path.Combine(directory, "SHA256SUMS"), token);
        Dictionary<string, string> checks = hashes(sums);
        await Parallel.ForEachAsync(Groups, token, async (group, ct) =>
        {
            string relative = $"Runs/{group}/best.pt";
            await using FileStream file = File.OpenRead(Path.Combine(directory, relative));
            if (file.Length is <= 0 or > MaxWeightBytes || !Convert.ToHexString(await SHA256.HashDataAsync(file, ct))
                    .Equals(checks[relative], StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException($"Model checksum mismatch for {group}.");
        });
    }

    public async Task<ModelRelease?> CachedAsync(CancellationToken token)
    {
        try
        {
            if (!File.Exists(ActiveFile))
                return null;
            ModelRelease? model = JsonSerializer.Deserialize<ModelRelease>(await File.ReadAllTextAsync(ActiveFile, token));
            if (model?.Valid != true)
                return null;
            await verifyAsync(Path.GetDirectoryName(Runs(model))!, token);
            return model;
        }
        catch (Exception e) when (e is IOException or JsonException or UnauthorizedAccessException or InvalidDataException)
        {
            return null;
        }
    }

    public async Task InstallAsync(ModelRelease model, PythonRunner runner, CancellationToken token)
    {
        if (!model.Valid)
            throw new InvalidDataException("Invalid release tag or revision.");
        string source = $"{Repository}/resolve/{model.Commit}/";
        string version = Path.Combine(root, model.Tag);
        string staging = Path.Combine(version, Guid.NewGuid().ToString("N"));
        string target = Path.GetDirectoryName(Runs(model))!;
        string pointer = staging + ".json";
        Directory.CreateDirectory(staging);
        try
        {
            string sums = await Client.GetStringAsync(source + "SHA256SUMS", token);
            hashes(sums);
            await File.WriteAllTextAsync(Path.Combine(staging, "SHA256SUMS"), sums, token);
            await Parallel.ForEachAsync(Groups, token, async (group, ct) =>
            {
                string relative = $"Runs/{group}/best.pt";
                string file = Path.Combine(staging, relative);
                Directory.CreateDirectory(Path.GetDirectoryName(file)!);
                using HttpResponseMessage response = await Client.GetAsync(source + relative,
                    HttpCompletionOption.ResponseHeadersRead, ct);
                response.EnsureSuccessStatusCode();
                await response.Content.LoadIntoBufferAsync(MaxWeightBytes, ct);
                await File.WriteAllBytesAsync(file, await response.Content.ReadAsByteArrayAsync(ct), ct);
            });
            await verifyAsync(staging, token);
            await runner.ValidateAsync(Path.Combine(staging, "Runs"), token);
            await File.WriteAllTextAsync(pointer, JsonSerializer.Serialize(model), token);
            token.ThrowIfCancellationRequested();
            if (Directory.Exists(target))
            {
                try
                {
                    await verifyAsync(target, token);
                }
                catch (Exception e) when (e is IOException or InvalidDataException)
                {
                    Directory.Move(target, staging + ".corrupt");
                }
            }
            if (!Directory.Exists(target))
                Directory.Move(staging, target);
            File.Move(pointer, ActiveFile, true);
        }
        finally
        {
            if (Directory.Exists(staging))
                Directory.Delete(staging, true);
            File.Delete(pointer);
        }
    }
}
