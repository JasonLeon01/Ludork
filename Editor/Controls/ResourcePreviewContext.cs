using Ludork.Models;
using Ludork.Services;
using System;

namespace Ludork.Controls;

internal sealed class ResourcePreviewContext(ProjectDataStore data, BlueprintGraphPort? port = null, bool compact = false)
{
    public ProjectDataStore Data { get; } = data;
    public bool IsNode { get; } = port is not null;
    public bool Compact { get; } = compact || port is not null;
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
