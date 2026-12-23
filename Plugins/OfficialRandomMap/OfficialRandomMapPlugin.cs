using Ludork.Plugin.Abstractions;
using Ludork.Plugin.Avalonia;
using Ludork.Plugins.OfficialRandomMap.UI;
using Ludork.Plugins.OfficialRandomMap.MapML;
using System;
using System.Threading.Tasks;

namespace Ludork.Plugins.OfficialRandomMap;

public sealed class OfficialRandomMapPlugin : IEditorPlugin
{
    public void Register(IPluginRegistrar registrar)
    {
        ArgumentNullException.ThrowIfNull(registrar);
        PluginLocalizer localizer = PluginLocalizer.LoadDirectory(
            registrar.PluginDirectory,
            registrar.EditorLanguage);
        PluginMapContextMenuCommand command = new(
            "Ludork.OfficialRandomMap.Open",
            100,
            localizer.Text("menuLabel"),
            context => OpenAsync(context, localizer));
        registrar.RegisterMapContextMenuCommand(command);
        registrar.RegisterToolset(new MapTools(registrar.PluginDirectory, registrar.PluginDataDirectory).Create());
    }

    private static async Task<PluginResult> OpenAsync(
        PluginMapContextMenuContext context,
        PluginLocalizer localizer)
    {
        if (context.UserInterface is not IAvaloniaPluginUserInterface avaloniaUi)
        {
            string error = localizer.Text("requiresAvalonia");
            await context.UserInterface.ShowMessageAsync(
                localizer.Text("operationFailed"),
                error,
                PluginMessageKind.Error,
                context.CancellationToken);
            return PluginResult.Failed(error);
        }

        RandomMapWindow window = new(
            context, localizer);
        await window.ShowDialog(avaloniaUi.Owner);
        return PluginResult.Completed();
    }
}
