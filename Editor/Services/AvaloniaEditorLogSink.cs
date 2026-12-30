using Avalonia.Logging;
using System;
using System.Globalization;
using System.Text;

namespace Ludork.Services;

internal sealed class AvaloniaEditorLogSink : ILogSink
{
    public bool IsEnabled(LogEventLevel level, string area) =>
        level >= LogEventLevel.Warning;

    public void Log(LogEventLevel level, string area, object? source, string messageTemplate)
    {
        if (!IsEnabled(level, area))
            return;
        write(level, area, source, messageTemplate);
    }

    public void Log(LogEventLevel level, string area, object? source, string messageTemplate, params object?[] propertyValues)
    {
        if (!IsEnabled(level, area))
            return;
        write(level, area, source, formatTemplate(messageTemplate, propertyValues));
    }

    private static void write(LogEventLevel level, string area, object? source, string message)
    {
        string prefix = string.IsNullOrWhiteSpace(area) ? string.Empty : $"[{area}] ";
        string sourceText = source is null ? string.Empty : $"({source.GetType().Name}) ";
        string fullMessage = prefix + sourceText + message;
        EditorLogLevel mapped = level switch
        {
            LogEventLevel.Fatal => EditorLogLevel.Fatal,
            LogEventLevel.Error => EditorLogLevel.Error,
            LogEventLevel.Warning => EditorLogLevel.Warning,
            LogEventLevel.Information => EditorLogLevel.Info,
            _ => EditorLogLevel.Debug,
        };
        EditorLog.Write(mapped, "Avalonia", fullMessage);
    }

    private static string formatTemplate(string template, object?[] values)
    {
        if (values.Length == 0 || string.IsNullOrEmpty(template))
            return template;
        StringBuilder result = new(template.Length + values.Length * 16);
        int valueIndex = 0;
        int position = 0;
        while (position < template.Length)
        {
            int open = template.IndexOf('{', position);
            if (open < 0 || valueIndex >= values.Length)
            {
                result.Append(template, position, template.Length - position);
                break;
            }
            if (open + 1 < template.Length && template[open + 1] == '{')
            {
                result.Append(template, position, open - position + 1);
                position = open + 2;
                continue;
            }
            int close = template.IndexOf('}', open + 1);
            if (close < 0)
            {
                result.Append(template, position, template.Length - position);
                break;
            }
            result.Append(template, position, open - position);
            object? value = values[valueIndex++];
            result.Append(value switch
            {
                null => "null",
                IFormattable formattable => formattable.ToString(null, CultureInfo.InvariantCulture),
                _ => value.ToString(),
            });
            position = close + 1;
        }
        return result.ToString();
    }
}
