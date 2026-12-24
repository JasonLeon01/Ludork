using Ludork.Plugin.Abstractions;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.Json.Serialization;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Plugins.OfficialRandomMap.Mota;

internal sealed record MotaOptions(
    string Mode, string SavePath, string PlayerKey, int Hp, int Attack, int Defense,
    string EnemyDirectory, string ItemDirectory);

internal sealed record MotaPlayer(string Key, string Name, int Hp, int Attack, int Defense);

internal sealed record MotaCandidate(string Reference, MotaRole Role, double Value);

internal sealed class MotaCatalog(IMapEditorHost host, string pluginDirectory)
{
    private sealed record Result(
        MotaPlayer[] Players, string SelectedPlayerKey, string StartMapKey, int StartX, int StartY,
        MotaCandidate[] Candidates);

    private static readonly JsonSerializerOptions responseFormat = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        RespectNullableAnnotations = true,
        RespectRequiredConstructorParameters = true,
        Converters = { new JsonStringEnumConverter<MotaRole>(allowIntegerValues: false) }
    };

    public async Task<MotaEvaluation> EvaluateAsync(MotaOptions options, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (options.Mode is not ("initial" or "manual" or "save"))
            throw new InvalidDataException("Unknown reference player mode.");
        if (options.Mode == "manual" && (options.Hp < 1 || options.Attack < 0 || options.Defense < 0))
            throw new InvalidDataException("Enter positive HP and non-negative ATK and DEF.");
        if (options.Mode == "save" && (!Path.IsPathFullyQualified(options.SavePath)
            || Path.GetExtension(options.SavePath).ToLowerInvariant() is not (".json" or ".ldc")
            || !File.Exists(options.SavePath)))
            throw new InvalidDataException("Choose an existing .json or .ldc player save.");

        if (!TryGetEnemyPrefix(host.ProjectPath, options.EnemyDirectory, out string enemies))
            throw new InvalidDataException("Select an existing enemy folder under Data/Blueprints without links.");
        if (!tryGetDirectory(options.ItemDirectory, out string directory))
            throw new InvalidDataException("Select a directory relative to Data/Blueprints.");
        string items = directoryPrefix(directory);
        JsonArray references = [];
        HashSet<string> requested = new(StringComparer.Ordinal);
        foreach (PluginActorBlueprintSummary blueprint in host.ListActorBlueprints())
        {
            string key = blueprint.Key;
            bool enemy = key.StartsWith(enemies, StringComparison.Ordinal);
            bool item = key.StartsWith(items, StringComparison.Ordinal)
                || items == "Data.Blueprints.Items." && key.StartsWith("Data.Blueprints.Consumables.", StringComparison.Ordinal);
            bool door = key.StartsWith("Data.Blueprints.Doors.", StringComparison.Ordinal);
            bool stair = key.StartsWith("Data.Blueprints.Teleportations.", StringComparison.Ordinal);
            if ((enemy || item || door || stair) && requested.Add(key))
                references.Add(new JsonObject
                {
                    ["reference"] = key, ["enemy"] = enemy, ["item"] = item, ["door"] = door, ["stair"] = stair
                });
        }
        JsonObject request = new()
        {
            ["mode"] = options.Mode,
            ["savePath"] = options.Mode == "save" ? options.SavePath : string.Empty,
            ["playerKey"] = options.Mode == "save" ? options.PlayerKey : string.Empty,
            ["hp"] = options.Hp,
            ["attack"] = options.Attack,
            ["defense"] = options.Defense,
            ["blueprints"] = references
        };
        string script = Path.Combine(pluginDirectory, "Mota", "Evaluate.lua");
        PluginProjectScriptResult response = await host.RunProjectScriptAsync(script, request, cancellationToken);
        cancellationToken.ThrowIfCancellationRequested();
        if (!response.Success || response.Data is null)
            throw new InvalidDataException(response.Error);
        if (response.Data["success"]?.GetValue<bool>() != true)
            throw new InvalidDataException(response.Data["error"]?.GetValue<string>() ?? "MOTA evaluation failed.");
        Result result = response.Data.Deserialize<Result>(responseFormat)
            ?? throw new InvalidDataException("Expected a MOTA evaluation result.");
        if (result.Players.Any(player => player is null || string.IsNullOrWhiteSpace(player.Key))
            || result.Players.DistinctBy(player => player.Key).Count() != result.Players.Length)
            throw new InvalidDataException("Invalid or duplicate player key.");
        MotaPlayer selected = result.Players.FirstOrDefault(player => player.Key == result.SelectedPlayerKey)
            ?? throw new InvalidDataException("The selected player is missing.");
        if (options.Mode == "manual"
            && (selected.Hp != options.Hp || selected.Attack != options.Attack || selected.Defense != options.Defense))
            throw new InvalidDataException("The project changed the supplied player attributes.");
        foreach (MotaCandidate candidate in result.Candidates)
            if (candidate is null || !requested.Remove(candidate.Reference) || !double.IsFinite(candidate.Value)
                || candidate.Value < 0 || !Enum.IsDefined(candidate.Role))
                throw new InvalidDataException("Invalid or duplicate MOTA Actor candidate.");
        return new MotaEvaluation(result.Players, selected, result.StartMapKey, result.StartX, result.StartY, result.Candidates);
    }

    internal static bool TryGetEnemyPrefix(string project, string path, out string prefix)
    {
        prefix = string.Empty;
        if (!tryGetDirectory(path, out string directory))
            return false;
        foreach (string part in new[] { "Data", "Blueprints" }.Concat(directory.Split('/')))
        {
            project = Path.Combine(project, part);
            DirectoryInfo entry = new(project);
            if (!entry.Exists || (entry.Attributes & FileAttributes.ReparsePoint) != 0)
                return false;
        }
        prefix = directoryPrefix(directory);
        return true;
    }

    private static bool tryGetDirectory(string path, out string directory)
    {
        directory = path.Trim().Replace('\\', '/').TrimEnd('/');
        return !directory.Contains(':') && directory.Split('/').All(part => part.Length != 0 && !part.Contains('.'));
    }

    private static string directoryPrefix(string directory) => "Data.Blueprints." + directory.Replace('/', '.') + ".";
}
