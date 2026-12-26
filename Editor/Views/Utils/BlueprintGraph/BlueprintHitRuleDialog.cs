using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Layout;
using Ludork.Services;
using System.Globalization;
using System.Threading.Tasks;

namespace Ludork.Views.Utils.BlueprintGraph;

internal sealed class BlueprintHitRuleDialog : Window
{
    private readonly ComboBox mode;
    private readonly NumericUpDown count;

    private string hitMode => mode.SelectedIndex switch { 1 => "nth", 2 => "every", _ => "always" };

    private BlueprintHitRuleDialog(BlueprintBreakpoint point)
    {
        Title = LocaleService.Get("BP_DEBUG_HIT_RULE");
        Width = 470;
        CanResize = false;
        SizeToContent = SizeToContent.Height;
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        Background = EditorTheme.Brush("Background");
        FontFamily = EditorTheme.FontFamily;
        EditorWindowIcon.Apply(this);
        mode = new ComboBox
        {
            HorizontalAlignment = HorizontalAlignment.Stretch,
            ItemsSource = new[]
            {
                LocaleService.Get("BP_DEBUG_HIT_ALWAYS"),
                LocaleService.Get("BP_DEBUG_HIT_NTH"),
                LocaleService.Get("BP_DEBUG_HIT_EVERY"),
            },
            SelectedIndex = point.HitMode switch { "nth" => 1, "every" => 2, _ => 0 },
        };
        string modeLabel = LocaleService.Get("BP_DEBUG_HIT_MODE");
        AutomationProperties.SetName(mode, modeLabel);
        count = EditorInputs.CreateNumericUpDown(point.HitEvery, 1, int.MaxValue, 1);
        count.ParsingNumberStyle = NumberStyles.Integer;
        AutomationProperties.SetName(count, "N");
        Button cancel = new() { Content = LocaleService.Get("CANCEL"), IsCancel = true };
        Button confirm = new() { Content = LocaleService.Get("CONFIRM"), IsDefault = true };
        cancel.Classes.Add("dialog");
        confirm.Classes.Add("dialog");
        confirm.Classes.Add("accent");
        cancel.Click += (_, _) => Close(false);
        confirm.Click += (_, _) => Close(true);
        void update()
        {
            count.IsEnabled = hitMode != "always";
            confirm.IsEnabled = !count.IsEnabled || int.TryParse(count.Text, out int value) && value > 0 && count.Value == value;
        }
        mode.SelectionChanged += (_, _) => update();
        count.PropertyChanged += (_, args) =>
        {
            if (args.Property == NumericUpDown.ValueProperty || args.Property == NumericUpDown.TextProperty)
                update();
        };
        update();
        BlueprintDebugPosition position = point.Position;
        StackPanel form = new()
        {
            Margin = new Thickness(20),
            Spacing = 12,
            Children =
            {
                BlueprintDebugInspector.Label($"{position.Graph} / {position.Event}   #{position.Node + 1}", "TextMuted"),
                EditorFormRows.Create(modeLabel, mode),
                EditorFormRows.Create("N", count),
                new StackPanel
                {
                    HorizontalAlignment = HorizontalAlignment.Right,
                    Orientation = Orientation.Horizontal,
                    Spacing = 8,
                    Children = { cancel, confirm },
                },
            },
        };
        Content = form;
    }

    public static async Task EditAsync(Control anchor, BlueprintDebugSession debug, BlueprintBreakpoint point)
    {
        if (TopLevel.GetTopLevel(anchor) is not Window owner)
            return;
        BlueprintHitRuleDialog dialog = new(point);
        if (await dialog.ShowDialog<bool>(owner))
            debug.SetHitRule(point, dialog.hitMode, dialog.hitMode == "always" ? 1 : (int)dialog.count.Value!.Value);
    }
}
