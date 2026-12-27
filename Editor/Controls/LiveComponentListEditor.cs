using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Controls.Templates;
using Avalonia.Data;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Threading;
using Avalonia.VisualTree;
using CommunityToolkit.Mvvm.ComponentModel;
using Ludork.Models;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net.Sockets;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Controls;

internal sealed class LiveComponentListEditor : Grid
{
    private const int PageSize = 32;
    private readonly LiveComponentList target;
    private readonly BlueprintVariableField field;
    private readonly ListBox list = new() { Focusable = true, MaxHeight = EditorInputs.FieldMinHeight * 5 };
    private readonly TextBlock count = new() { VerticalAlignment = VerticalAlignment.Center };
    private readonly TextBlock message = new() { TextWrapping = TextWrapping.Wrap, Foreground = EditorTheme.Brush("TextMuted") };
    private readonly NumericUpDown pageNumber = EditorInputs.CreateNumericUpDown(1, 1, 1, 1, false);
    private readonly TextBlock pages = new() { VerticalAlignment = VerticalAlignment.Center };
    private readonly Button previous = new() { Content = "‹" };
    private readonly Button next = new() { Content = "›" };
    private readonly Button retry = new() { Content = LocaleService.Get("RETRY"), IsVisible = false };
    private readonly Button add;
    private readonly StackPanel navigation;
    private int offset;
    private int total;
    private int requestId;
    private long revision = -1;
    private bool updating;
    private bool requesting;
    private bool structural;
    private bool attached;
    private bool hasDraft;
    private CancellationTokenSource? reads;

    internal LiveComponentListEditor(LiveComponentList target, BlueprintVariableField field,
        BlueprintVariableForm owner, JsonNode? texture)
    {
        this.target = target;
        this.field = field;
        Detail = new BlueprintVariableForm
        {
            AssetsDirectory = owner.AssetsDirectory,
            ProjectDirectory = owner.ProjectDirectory,
            CellSize = owner.CellSize,
            ResourcePreviews = owner.ResourcePreviews,
            EnumService = owner.EnumService,
            IsReadOnly = owner.IsReadOnly || field.IsReadOnly,
            UseWholeTextureDefault = true,
        };
        if (IsSprite)
            Detail.SetDependencyValue("texture", texture);
        Detail.ValueChanged += async (_, args) =>
        {
            if (!updating && !structural && IsEffectivelyEnabled && Selected is Row row)
                await sendAsync("set", row.Id, args.Name, args.Value);
        };
        Detail.LostFocus += (_, _) => Dispatcher.UIThread.Post(() =>
        {
            if (attached && hasDraft && !requesting && Detail.CanSuspend)
                showSelection();
        }, DispatcherPriority.Background);
        list.ItemTemplate = new FuncDataTemplate<Row>((row, _) =>
        {
            TextBlock text = new() { TextTrimming = TextTrimming.CharacterEllipsis };
            if (row is not null)
                text.Bind(TextBlock.TextProperty, new Binding(nameof(Row.Label)) { Source = row });
            return text;
        });
        list.SelectionChanged += (_, _) =>
        {
            if (!updating)
            {
                if (!retry.IsVisible)
                    showMessage(null);
                showSelection();
            }
        };
        AddHandler(PointerPressedEvent, (_, args) =>
        {
            if (args.Source is Visual visual && !Detail.IsVisualAncestorOf(visual)
                && (!Detail.CanSwitchFields() || args.GetCurrentPoint(this).Properties.IsRightButtonPressed && !canEditList))
                args.Handled = true;
        }, RoutingStrategies.Tunnel);
        list.AddHandler(ContextRequestedEvent, onContextRequested, RoutingStrategies.Tunnel);
        list.KeyDown += onListKeyDown;
        add = new Button { Content = LocaleService.Get(IsSprite ? "SPRITE_INSTANCE_ADD" : "LIVE_DEBUG_ADD_ITEM") };
        add.Click += async (_, _) => await sendAsync("add");
        retry.Click += async (_, _) =>
        {
            if (!requesting && Detail.CanSwitchFields())
                await sendAsync("read", Selected?.Id ?? 0);
        };
        Grid header = new() { ColumnDefinitions = new ColumnDefinitions("*,Auto"), Children = { count, add } };
        SetColumn(add, 1);
        ToolTip.SetTip(previous, LocaleService.Get("LIVE_DEBUG_PREVIOUS_PAGE"));
        ToolTip.SetTip(next, LocaleService.Get("LIVE_DEBUG_NEXT_PAGE"));
        pageNumber.Width = 86;
        previous.Click += async (_, _) => await changePageAsync(offset - PageSize);
        next.Click += async (_, _) => await changePageAsync(offset + PageSize);
        pageNumber.ValueChanged += async (_, _) =>
        {
            if (!updating && pageNumber.Value is decimal value && value == decimal.Truncate(value))
                await changePageAsync(((int)value - 1) * PageSize);
        };
        navigation = new StackPanel
        {
            Orientation = Orientation.Horizontal, Spacing = 6, HorizontalAlignment = HorizontalAlignment.Center,
            Children = { previous, pageNumber, pages, next }, IsVisible = false
        };
        RowDefinitions = new RowDefinitions("Auto,Auto,Auto,Auto,Auto");
        RowSpacing = 5;
        Children.Add(header);
        Children.Add(list);
        Children.Add(navigation);
        Grid feedback = new() { ColumnDefinitions = new ColumnDefinitions("*,Auto"), ColumnSpacing = 6, Children = { message, retry } };
        SetColumn(retry, 1);
        Children.Add(feedback);
        Children.Add(Detail);
        for (int index = 0; index < Children.Count; ++index)
            SetRow(Children[index], index);
        count.Text = LocaleService.Get("LOADING");
        add.IsEnabled = false;
        message.IsVisible = false;
    }

    internal BlueprintVariableForm Detail { get; }
    private bool IsSprite => target.Member == "instances";
    private Row? Selected => list.SelectedItem as Row;
    private bool canEditList => attached && revision >= 0 && !structural && target.IsCurrent && IsEffectivelyEnabled
        && !field.IsReadOnly && !Detail.IsReadOnly;

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs args)
    {
        base.OnAttachedToVisualTree(args);
        attached = true;
        reads = new CancellationTokenSource();
        target.Session.ListRevisionChanged += onRevisionChanged;
        _ = sendAsync("read", Selected?.Id ?? 0);
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs args)
    {
        target.Session.ListRevisionChanged -= onRevisionChanged;
        attached = false;
        requesting = structural = false;
        ++requestId;
        reads?.Cancel();
        reads?.Dispose();
        reads = null;
        list.ContextMenu?.Close();
        list.ContextMenu = null;
        base.OnDetachedFromVisualTree(args);
    }

    private void onRevisionChanged(string actorId, string component, string member, long current)
    {
        if (actorId == target.ActorId && component == target.Component && member == target.Member
            && current != revision && !requesting && target.IsCurrent && list.ContextMenu?.IsOpen != true)
            _ = sendAsync("read", Selected?.Id ?? 0);
    }

    private Task changePageAsync(int start)
    {
        if (start >= 0 && start < total && start != offset && !structural && target.IsCurrent && Detail.CanSwitchFields())
            return sendAsync("read", start: start);
        restorePageNumber();
        return Task.CompletedTask;
    }

    private void restorePageNumber()
    {
        updating = true;
        pageNumber.Value = offset / PageSize + 1;
        updating = false;
    }

    private async Task<bool> sendAsync(string operation, int id = 0, string? member = null, JsonNode? value = null, int? start = null)
    {
        bool edit = operation != "read";
        bool structure = edit && operation != "set";
        if (!attached || !target.IsCurrent || structural || edit && !canEditList
            || structure && !Detail.CanSwitchFields())
            return false;
        int serial = ++requestId;
        requesting = true;
        structural = structure;
        JsonObject response;
        try
        {
            response = await target.RequestAsync(operation, start ?? offset, PageSize, id, member, value,
                edit ? CancellationToken.None : reads!.Token);
        }
        catch (OperationCanceledException)
        {
            if (serial == requestId && attached && start.HasValue)
                restorePageNumber();
            return false;
        }
        catch (Exception exception) when (exception is IOException or SocketException or TimeoutException or InvalidOperationException)
        {
            response = new JsonObject
            {
                ["code"] = exception is TimeoutException ? "timeout" : "transport_error",
                ["error"] = exception.Message,
            };
        }
        finally
        {
            if (serial == requestId)
                requesting = structural = false;
        }
        if (!attached || serial != requestId || !target.IsCurrent)
            return false;
        if (!LiveComponentPage.TryRead(response, target, PageSize, out JsonObject page)
            || JsonScalar.Int32(page["offset"]) % PageSize != 0
            || JsonScalar.Int64(page["revision"]) < revision
            || id != 0 && !structure && !JsonScalar.Bool(page, "selectionLost") && JsonScalar.Int32(page["selectedId"]) != id)
        {
            if (edit)
            {
                if (!await sendAsync("read", Selected?.Id ?? 0) || !attached || requestId != serial + 1 || !target.IsCurrent)
                    return false;
                if (Detail.CanSwitchFields())
                    showSelection();
            }
            else
                restorePageNumber();
            showFailure(response, edit);
            return false;
        }
        if (id != 0 && !structure && Selected?.Id != id)
        {
            _ = sendAsync("read", Selected?.Id ?? 0);
            return false;
        }
        applyPage(page, structure, member == "kind" || start.HasValue);
        return true;
    }

    private void applyPage(JsonObject page, bool focus, bool rebuild)
    {
        int? oldId = Selected?.Id;
        bool lost = JsonScalar.Bool(page, "selectionLost");
        int selected = JsonScalar.Int32(page["selectedId"]);
        int pageOffset = JsonScalar.Int32(page["offset"]);
        Row[] rows = page["rows"]!.AsArray()
            .Select((entry, index) => new Row(JsonScalar.Int32(entry!["id"]), pageOffset + index, entry["value"]!.AsObject()))
            .ToArray();
        revision = JsonScalar.Int64(page["revision"]);
        total = JsonScalar.Int32(page["count"]);
        offset = pageOffset;
        updating = true;
        if (list.ItemsSource is Row[] current && current.Length == rows.Length
            && current.Zip(rows).All(pair => pair.First.Id == pair.Second.Id && pair.First.Index == pair.Second.Index))
        {
            for (int i = 0; i < current.Length; i++)
                current[i].Update(rows[i].Value);
        }
        else
            list.ItemsSource = rows;
        list.SelectedIndex = lost || rows.Length == 0 ? -1 : selected == 0 ? 0 : Array.FindIndex(rows, row => row.Id == selected);
        list.IsVisible = rows.Length != 0;
        add.IsEnabled = !field.IsReadOnly && !Detail.IsReadOnly;
        count.Text = string.Format(LocaleService.Get(IsSprite ? "SPRITE_INSTANCES_COUNT" : "LIVE_DEBUG_ITEMS_COUNT"), total);
        int pageCount = 1 + Math.Max(0, total - 1) / PageSize;
        navigation.IsVisible = pageCount > 1;
        pageNumber.Maximum = pageCount;
        pageNumber.Value = offset / PageSize + 1;
        pages.Text = $"/ {pageCount}";
        previous.IsEnabled = offset > 0;
        next.IsEnabled = offset + rows.Length < total;
        updating = false;
        showMessage(lost ? LocaleService.Get("LIVE_DEBUG_ITEM_GONE") : total == 0 ? LocaleService.Get("EMPTY") : null);
        if (focus || rebuild || Selected?.Id != oldId || Detail.CanSuspend)
            showSelection();
        else
            hasDraft = true;
        if (focus && Selected is not null)
        {
            list.ScrollIntoView(list.SelectedIndex);
            list.Focus();
            int serial = requestId;
            Dispatcher.UIThread.Post(() =>
            {
                if (attached && serial == requestId && list.SelectedIndex >= 0 && list.IsKeyboardFocusWithin)
                    list.ContainerFromIndex(list.SelectedIndex)?.Focus();
            }, DispatcherPriority.Loaded);
        }
    }

    private void showFailure(JsonObject response, bool edit)
    {
        if (revision < 0)
            count.Text = string.Format(LocaleService.Get(IsSprite ? "SPRITE_INSTANCES_COUNT" : "LIVE_DEBUG_ITEMS_COUNT"), "—");
        string? diagnostic = JsonScalar.String(response["error"]);
        string? key = (JsonScalar.String(response["code"]) ?? diagnostic) switch
        {
            "stale_item" => "LIVE_DEBUG_ITEM_GONE",
            "stale_context" => "LIVE_DEBUG_LIST_EXPIRED",
            "actor_missing" or "Unknown component list" => "LIVE_DEBUG_LIST_GONE",
            "Component list is not editable" => "LIVE_DEBUG_LIST_READ_ONLY",
            "timeout" or "Live Debug request timed out." => "LIVE_DEBUG_LIST_TIMEOUT",
            "transport_error" => "LIVE_DEBUG_LIST_CONNECTION",
            "request_too_large" => "LIVE_DEBUG_LIST_TOO_LARGE",
            "Unknown billboard image" => "LIVE_DEBUG_LIST_IMAGE",
            "Invalid component list page" or "Invalid billboard item kind" or "Invalid billboard font size"
                or "Invalid colour channel" or "Invalid component field dimensions" or "Expected a finite float"
                or "List value outside integer range" or "List item cannot move further" => "LIVE_DEBUG_LIST_INVALID_VALUE",
            _ when JsonScalar.Bool(response, "success") => "LIVE_DEBUG_LIST_INVALID_PAGE",
            _ => null,
        };
        string reason = key is null ? string.Empty : LocaleService.Get(key);
        string text = edit
            ? key is null ? LocaleService.Get("LIVE_DEBUG_EDIT_REJECTED") : reason
            : (LocaleService.Get("LIVE_DEBUG_LIST_READ_FAILED") + " " + reason).TrimEnd();
        showMessage(text, diagnostic, !edit);
    }

    private void showMessage(string? text, string? diagnostic = null, bool canRetry = false)
    {
        message.Text = text;
        message.IsVisible = !string.IsNullOrEmpty(text);
        ToolTip.SetTip(message, diagnostic);
        retry.IsVisible = canRetry;
    }

    private void showSelection()
    {
        hasDraft = false;
        updating = true;
        if (Selected is not { } row)
            Detail.Clear();
        else
        {
            BlueprintVariableField[] members = SpriteInstanceListEditor.ItemFields(field, row.Value, IsSprite);
            if (IsSprite)
            {
                foreach (BlueprintVariableField member in members)
                {
                    if (member.Name == "rotation")
                        member.Value = displayFloat(member.Value);
                    else if (member.Name is "position" or "origin" or "scale" && member.Value is JsonArray vector)
                        for (int i = 0; i < vector.Count; i++)
                            vector[i] = displayFloat(vector[i]);
                }
            }
            else
            {
                bool image = JsonScalar.String(row.Value["kind"]) == "image";
                members = members.Where(child => child.Name == "kind" ||
                    (image ? child.Name == "image" : child.Name is "text" or "fontSize" or "color")).ToArray();
            }
            if (!Detail.TryUpdateFieldValues(members))
                Detail.SetFields(members);
        }
        updating = false;
    }

    private static double displayFloat(JsonNode? value)
    {
        float number = (float)JsonScalar.Number(value);
        return double.Parse(number.ToString("R", CultureInfo.InvariantCulture), CultureInfo.InvariantCulture);
    }

    private async void onListKeyDown(object? sender, KeyEventArgs args)
    {
        string? op = args.KeyModifiers == KeyModifiers.None && args.Key == Key.Insert ? "add"
            : Selected is null ? null
            : args.KeyModifiers == KeyModifiers.None && args.Key is Key.Delete or Key.Back ? "remove"
            : args.KeyModifiers == EditorShortcuts.PrimaryModifier && args.Key == Key.D ? "duplicate" : null;
        if (op is null || !list.IsKeyboardFocusWithin)
            return;
        args.Handled = true;
        if (!canEditList || !Detail.CanSwitchFields())
            return;
        await sendAsync(op, op == "add" ? 0 : Selected!.Id);
    }

    private void onContextRequested(object? sender, ContextRequestedEventArgs args)
    {
        bool pointer = args.TryGetPosition(list, out Point point);
        args.Handled = true;
        if (!pointer && !list.IsKeyboardFocusWithin || !canEditList || !Detail.CanSwitchFields())
            return;
        int index = list.SelectedIndex;
        if (pointer)
        {
            Visual? hit = list.InputHitTest(point) as Visual;
            while (hit is not null && hit != list && hit is not ListBoxItem)
                hit = hit.GetVisualParent();
            index = hit is ListBoxItem item ? list.IndexFromContainer(item) : -1;
        }
        if (index >= 0)
            list.SelectedIndex = index;
        int rowId = index < 0 ? 0 : Selected?.Id ?? 0;
        MenuItem command(string key, string op, bool enabled)
        {
            MenuItem item = new() { Header = LocaleService.Get(key), IsEnabled = enabled && !structural };
            item.Click += async (_, _) => await sendAsync(op, op == "add" ? 0 : rowId);
            return item;
        }
        ContextMenu menu = new()
        {
            Placement = pointer ? PlacementMode.Pointer : PlacementMode.Bottom,
            PlacementTarget = !pointer && index >= 0 ? list.ContainerFromIndex(index) ?? list : list,
            ItemsSource = new[]
            {
                command(IsSprite ? "SPRITE_INSTANCE_ADD" : "LIVE_DEBUG_ADD_ITEM", "add", true),
                command("DUPLICATE", "duplicate", rowId != 0),
                command("MOVE_UP", "up", rowId != 0 && offset + index > 0),
                command("MOVE_DOWN", "down", rowId != 0 && offset + index + 1 < total),
                command("DELETE", "remove", rowId != 0),
            }
        };
        list.ContextMenu = menu;
        menu.Open(list);
    }

    private sealed class Row(int id, int index, JsonObject value) : ObservableObject
    {
        public int Id { get; } = id;
        public int Index { get; } = index;
        public JsonObject Value { get; private set; } = value;

        public void Update(JsonObject current)
        {
            if (JsonNode.DeepEquals(current, Value))
                return;
            Value = current;
            OnPropertyChanged(nameof(Label));
        }

        public string Label
        {
            get
            {
                string summary = Value["position"] is JsonArray { Count: 2 } point
                    ? FormattableString.Invariant($"({displayFloat(point[0])}, {displayFloat(point[1])})")
                    : JsonScalar.String(Value[JsonScalar.String(Value["kind"]) == "image" ? "image" : "text"], string.Empty)
                        .Replace('\n', ' ').Replace('\r', ' ');
                return $"#{Index + 1}    {summary}";
            }
        }
    }
}
