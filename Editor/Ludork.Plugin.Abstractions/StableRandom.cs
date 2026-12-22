using System;
using System.Collections.Generic;

namespace Ludork.Plugin.Abstractions;

public sealed class StableRandom
{
    private uint state;

    public StableRandom(uint seed)
    {
        state = seed == 0 ? 0xA341316Cu : seed;
    }

    public int Next(int exclusiveMaximum)
    {
        if (exclusiveMaximum <= 0)
        {
            throw new ArgumentOutOfRangeException(nameof(exclusiveMaximum));
        }
        uint value = state;
        value ^= value << 13;
        value ^= value >> 17;
        value ^= value << 5;
        state = value;
        return (int)(value % (uint)exclusiveMaximum);
    }

    public int NextInclusive(int minimum, int maximum)
    {
        long count = (long)maximum - minimum + 1;
        if (count is < 1 or > int.MaxValue)
            throw new ArgumentOutOfRangeException(nameof(maximum));
        return minimum + Next((int)count);
    }

    public void Shuffle<T>(IList<T> values)
    {
        ArgumentNullException.ThrowIfNull(values);
        for (int index = values.Count - 1; index > 0; index--)
        {
            int other = Next(index + 1);
            (values[index], values[other]) = (values[other], values[index]);
        }
    }
}
