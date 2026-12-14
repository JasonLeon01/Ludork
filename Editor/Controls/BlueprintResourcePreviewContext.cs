using Ludork.Models;
using Ludork.Services;
using System;

namespace Ludork.Controls;

internal sealed class BlueprintResourcePreviewContext(ProjectDataStore data, BlueprintGraphPort? port = null)
{
    public ProjectDataStore Data { get; } = data;
    public bool Compact { get; } = port is not null;
    public bool CanClearRegion { get; } = port?.HasUnsetDefault == true;
    public bool Active { get; private set; } = port is null;
    public event EventHandler? ActivityChanged;

    public void SetActive(bool active)
    {
        if (Active == active)
            return;
        Active = active;
        ActivityChanged?.Invoke(this, EventArgs.Empty);
    }
}
