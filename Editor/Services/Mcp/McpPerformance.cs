using Ludork.Views;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static class McpPerformance
{
    internal static IEnumerable<McpTool> Tools()
    {
        yield return new("performance_scan",
            "Open Performance Monitor and scan connected devices for running, monitor-enabled builds of this C++ Source project. Target IDs expire after 60 seconds or another scan.",
            McpAccess.Run, McpSchema.Object(), async (context, _, token) =>
            {
                requireDeviceSupport(context);
                PerformanceMonitorWindow window = context.OpenPerformanceMonitor();
                PerformanceMonitorSession monitor = window.Monitor;
                if (monitor.Busy || monitor.Current is not null)
                    throw new McpException("busy", "Wait for the current scan or detach the active device.");
                await monitor.ScanAsync(token);
                checkWindow(context, window);
                return new
                {
                    monitor.Status,
                    monitor.Diagnostics,
                    targets = monitor.Targets.Select(target => new
                    {
                        targetId = target.Id, target.Device.Platform, device = target.Device.Name,
                        target.ApplicationId, target.Version
                    }).ToArray()
                };
            }, ToolExecution.Observe);

        yield return new("performance_attach",
            "Subscribe to one running device game from this C++ Source project's latest performance_scan. Does not launch or install a game.",
            McpAccess.Run, McpSchema.Object(("targetId", McpSchema.String("Unexpired targetId from performance_scan."), true)),
            async (context, args, token) =>
            {
                requireDeviceSupport(context);
                PerformanceMonitorWindow window = context.PerformanceWindow
                    ?? throw new McpException("stale_target", "Scan again in this project.");
                PerformanceMonitorSession monitor = window.Monitor;
                if (monitor.Busy || monitor.Current is not null)
                    throw new McpException("busy", "Wait for the current operation or detach the active device.");
                string id = args["targetId"]!.GetValue<string>();
                PerformanceMonitorSession.AttachResult result = monitor.Targets.Any(target => target.Id == id)
                    ? await monitor.AttachAsync(id, token) : PerformanceMonitorSession.AttachResult.Stale;
                checkWindow(context, window);
                if (result == PerformanceMonitorSession.AttachResult.Busy)
                    throw new McpException("busy", "Another monitor is connected to the game. Scan again when it is available.");
                if (result != PerformanceMonitorSession.AttachResult.Attached)
                    throw new McpException("stale_target", "The selected game is unavailable. Scan again.");
                return status(window);
            }, ToolExecution.Observe);

        yield return new("performance_status",
            "Inspect the shared Performance Monitor. Summary covers the latest five seconds, independent of history selection. FPS uses valid main-frame start intervals.",
            McpAccess.Run, McpSchema.Object(), (context, _, _) => Task.FromResult(status(context.PerformanceWindow)),
            ToolExecution.Observe);

        yield return new("performance_detach",
            "Stop this C++ Source project's device subscription without stopping the game. Recent frames remain available for review.",
            McpAccess.Run, McpSchema.Object(("targetId", McpSchema.String("Current targetId from performance_status."), true)),
            async (context, args, _) =>
            {
                requireDeviceSupport(context);
                PerformanceMonitorWindow? window = context.PerformanceWindow;
                if (window?.Monitor.Current is not PerformanceTarget current
                    || current.Id != args["targetId"]!.GetValue<string>())
                    throw new McpException("stale_target", "This target is no longer attached.");
                await window.Monitor.DetachAsync();
                checkWindow(context, window);
                return status(window);
            }, ToolExecution.Observe);
    }

    private static void requireDeviceSupport(McpContext context)
    {
        if (context.Session.ProjectConfig.IsStandalone)
            throw new McpException("unsupported", "Device performance monitoring requires a C++ Source project.");
    }

    private static void checkWindow(McpContext context, PerformanceMonitorWindow window)
    {
        context.CheckOpen();
        if (context.PerformanceWindow != window)
            throw new McpException("monitor_closed", "Performance Monitor was closed.");
    }

    private static object status(PerformanceMonitorWindow? window)
    {
        if (window is null)
            return new { state = "closed" };
        PerformanceMonitorSession monitor = window.Monitor;
        return new
        {
            state = monitor.Busy ? "pending" : monitor.Current is not null ? "attached"
                : monitor.IsRemote ? "detached" : "local",
            monitor.Status,
            targetId = monitor.Current?.Id,
            source = monitor.Source is PerformanceTarget source
                ? new { source.Device.Platform, device = source.Device.Name, source.ApplicationId, source.Version }
                : null,
            monitor.DroppedBatches,
            summary = window.LatestSummary
        };
    }
}
