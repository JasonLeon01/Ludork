using System.Collections.Generic;
using System.Text;

namespace Ludork.Services;

internal static class LuaArgumentLayout
{
    internal const int LineWidth = 120;

    internal static string Format(string prefix, IReadOnlyList<string> arguments)
    {
        string singleLine = $"{prefix}({string.Join(", ", arguments)})";
        if (arguments.Count == 0 || singleLine.Length <= LineWidth)
            return singleLine;

        StringBuilder builder = new(prefix);
        builder.Append("(\n    ").Append(arguments[0]);
        int column = 4 + arguments[0].Length;
        for (int index = 1; index < arguments.Count; index++)
        {
            string argument = arguments[index];
            builder.Append(',');
            if (column + 2 + argument.Length > LineWidth)
            {
                builder.Append("\n    ");
                column = 4;
            }
            else
            {
                builder.Append(' ');
                column += 2;
            }
            builder.Append(argument);
            column += argument.Length;
        }
        return builder.Append("\n)").ToString();
    }
}
