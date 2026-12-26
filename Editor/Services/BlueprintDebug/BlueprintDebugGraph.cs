using System;

namespace Ludork.Services;

internal static class BlueprintDebugGraph
{
    internal static string MemberKey(string type, string member)
    {
        string segment = member is "." or ".." ? member.Replace(".", "%2E")
            : member.Replace("%", "%25").Replace("/", "%2F").Replace("\\", "%5C");
        return type + "/" + segment;
    }

    internal static bool TrySplitMember(string graph, out string type, out string member)
    {
        const string prefix = "General/";
        int split = graph.LastIndexOf('/');
        type = string.Empty;
        member = string.Empty;
        if (!graph.StartsWith(prefix, StringComparison.Ordinal) || split <= prefix.Length || split == graph.Length - 1)
            return false;
        type = graph[prefix.Length..split];
        member = Uri.UnescapeDataString(graph[(split + 1)..]);
        return prefix + MemberKey(type, member) == graph;
    }
}
