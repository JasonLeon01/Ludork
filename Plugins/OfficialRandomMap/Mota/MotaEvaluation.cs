using Ludork.Plugin.Abstractions;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Ludork.Plugins.OfficialRandomMap.Mota;

internal enum MotaRole
{
    Enemy = 2,
    Blocker = 3,
    YellowDoor = 4,
    BlueDoor = 5,
    RedDoor = 6,
    YellowKey = 8,
    BlueKey = 9,
    RedKey = 10,
    AttackGem = 11,
    DefenseGem = 12,
    Healing = 13,
    Upstairs = 17,
    Downstairs = 18
}

internal sealed class MotaEvaluation
{
    private readonly Dictionary<MotaRole, MotaCandidate[]> candidates;
    public IReadOnlyList<MotaPlayer> Players { get; }
    public MotaPlayer Player { get; }
    public string StartMapKey { get; }
    public int StartX { get; }
    public int StartY { get; }
    public bool HasEnemies => candidates.ContainsKey(MotaRole.Enemy);
    public bool HasBlockers => candidates.ContainsKey(MotaRole.Blocker);
    public IReadOnlyList<string> Missing { get; }

    internal MotaEvaluation(IReadOnlyList<MotaPlayer> players, MotaPlayer player, string startMapKey,
        int startX, int startY, IEnumerable<MotaCandidate> definitions)
    {
        Players = players;
        Player = player;
        StartMapKey = startMapKey;
        StartX = startX;
        StartY = startY;
        candidates = definitions.OrderBy(actor => actor.Value).ThenBy(actor => actor.Reference, StringComparer.Ordinal)
            .GroupBy(actor => actor.Role).ToDictionary(group => group.Key, group => group.ToArray());
        Missing = Enum.GetValues<MotaRole>()
            .Where(role => role != MotaRole.Blocker && !candidates.ContainsKey(role))
            .Select(role => role.ToString()).ToArray();
    }

    public IReadOnlyList<PluginMapActorPlacement> Place(int[][][] grid, int originX, int originY, int seed)
    {
        if (grid.Length != 3 || grid[0].Length is not (11 or 13)
            || grid.Any(plane => plane.Length != grid[0].Length || plane.Any(row => row.Length != grid[0].Length)))
            throw new InvalidDataException("Expected three matching 11×11 or 13×13 map planes.");
        StableRandom random = new(unchecked((uint)seed));
        Dictionary<MotaRole, string[]> choices = [];
        List<PluginMapActorPlacement> placements = [];
        for (int y = 0; y < grid[0].Length; y++)
            for (int x = 0; x < grid[0].Length; x++)
            {
                int label = grid[0][y][x];
                if (label is 0 or 1 or 19)
                    continue;
                MotaRole role = (MotaRole)label;
                if (!choices.TryGetValue(role, out string[]? references))
                {
                    if (!candidates.TryGetValue(role, out MotaCandidate[]? pool))
                        throw new InvalidDataException($"No matching Actor Blueprint for {role} at ({x}, {y}).");
                    references = chooseTiers(pool, role, random);
                    choices.Add(role, references);
                }
                int rank = role switch
                {
                    MotaRole.Enemy => grid[1][y][x],
                    MotaRole.AttackGem or MotaRole.DefenseGem or MotaRole.Healing => grid[2][y][x],
                    _ => 0
                };
                if (rank < 0 || rank >= references.Length)
                    throw new InvalidDataException($"Invalid {role} tier {rank} at ({x}, {y}).");
                placements.Add(new PluginMapActorPlacement(references[rank], originX + x, originY + y));
            }
        return placements;
    }

    private static string[] chooseTiers(MotaCandidate[] pool, MotaRole role, StableRandom random)
    {
        int count = role switch
        {
            MotaRole.Enemy => 5,
            MotaRole.AttackGem or MotaRole.DefenseGem => 3,
            MotaRole.Healing => 4,
            _ => 1
        };
        if (count == 1)
            return [pool[random.Next(pool.Length)].Reference];
        double[] strengths = pool.Select(actor => actor.Value).Distinct().ToArray();
        Dictionary<double, int> tiers = [];
        for (int index = 0; index < strengths.Length; index++)
            tiers[strengths[index]] = (int)Math.Round((double)index * (count - 1) / Math.Max(1, strengths.Length - 1));
        SortedDictionary<int, string> selected = [];
        foreach (IGrouping<int, MotaCandidate> group in pool.GroupBy(actor => tiers[actor.Value]))
            selected[group.Key] = group.ElementAt(random.Next(group.Count())).Reference;
        return Enumerable.Range(0, count)
            .Select(rank => selected[selected.Keys.MinBy(tier => Math.Abs(tier - rank))]).ToArray();
    }
}
