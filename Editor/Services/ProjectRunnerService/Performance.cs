using System;

namespace Ludork.Services;

public sealed partial class ProjectRunnerService
{
    private void writeOutput(string line)
    {
        if (line.StartsWith(PerformanceSamplePrefix, StringComparison.Ordinal)
            && PerformanceSample.TryParse(line[PerformanceSamplePrefix.Length..], out PerformanceSample sample, out string? diagnostic))
        {
            if (diagnostic is not null)
                OutputReceived?.Invoke(this, diagnostic);
            PerformanceSampleReceived?.Invoke(this, sample);
            return;
        }
        OutputReceived?.Invoke(this, line);
    }

    private void setState(ProjectRunState state)
    {
        if (State == state)
            return;
        State = state;
        StateChanged?.Invoke(this, state);
    }

    private void setCanSendCommand(bool value)
    {
        if (CanSendCommand == value)
            return;
        CanSendCommand = value;
        if (!value)
            cancelLiveDebugRequests();
        CommandAvailabilityChanged?.Invoke(this, value);
    }

}
