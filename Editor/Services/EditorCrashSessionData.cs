namespace Ludork.Services;

public sealed record EditorCrashSessionData(
    string SessionPath,
    string Status,
    int? ProcessId,
    string? Version,
    bool? IsDevelopment,
    string? OperatingSystem,
    string? Architecture,
    string? Runtime,
    string? LogFile,
    string? CrashFile,
    string? Source,
    string? StartedAt);
