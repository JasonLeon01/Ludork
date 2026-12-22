using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;

namespace Ludork.Services;

internal sealed class SnapshotDictionary<TSource, TResult>(
    IReadOnlyDictionary<string, TSource> source,
    Func<TSource, TResult> project) : IReadOnlyDictionary<string, TResult>
{
    public TResult this[string key] => project(source[key]);
    public IEnumerable<string> Keys => source.Keys.ToArray();
    public IEnumerable<TResult> Values => this.Select(pair => pair.Value);
    public int Count => source.Count;
    public bool ContainsKey(string key) => source.ContainsKey(key);

    public bool TryGetValue(string key, out TResult value)
    {
        if (source.TryGetValue(key, out TSource? item))
        {
            value = project(item);
            return true;
        }
        value = default!;
        return false;
    }

    public IEnumerator<KeyValuePair<string, TResult>> GetEnumerator()
    {
        foreach ((string key, TSource value) in source)
            yield return new KeyValuePair<string, TResult>(key, project(value));
    }

    IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();
}
