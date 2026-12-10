using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Ludork.Plugin.Avalonia;
using Ludork.Services;
using Ludork.Models;
using Ludork.ViewModels;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

public sealed partial class MapPanel
{
    private void handleActorPointerPressed(PointerPressedEventArgs args, (int X, int Y) grid)
    {
        if (!IsRuntimeEditing)
        {
            handleProjectActorPointerPressed(args, grid);
            return;
        }
        if (selectedLayerName is null)
            return;
        PointerPoint point = args.GetCurrentPoint(this);
        int? hit = getMapDisplayPosition(args.GetPosition(this), out int width, out int height) is { } mapPosition
            ? hitTestActor(selectedLayerName, mapPosition)
            : null;
        (string Layer, int Index)? target = resolveMapActorHit(selectedLayerName, hit);
        if (!point.Properties.IsLeftButtonPressed || point.Properties.IsRightButtonPressed)
            return;
        if (target is { } selected)
        {
            setSelectedActor(selected.Layer, selected.Index, true);
            if (canEditMap)
            {
                actorMoveIndex = selected.Index;
                actorMoveLayer = selected.Layer;
                movingRuntimeActorId = selectedRuntimeActorId;
                actorMoveOffset = default;
                if (IsRuntimeEditing && getSelectedActor() is MapActorSnapshot actor
                    && tryGetActorPosition(actor, out int actorX, out int actorY))
                    actorMoveOffset = (grid.X - actorX, grid.Y - actorY);
                capturePointer(args.Pointer);
            }
        }
        else if (canEditMap && !IsRuntimeEditing && !string.IsNullOrWhiteSpace(pendingActor))
            placeActor(pendingActor!, grid);
        else
            setSelectedActor(null, null, true);
        args.Handled = true;
        InvalidateVisual();
    }

    private void moveSelectedActor((int X, int Y) grid)
    {
        if (!canEditMap || actorMoveIndex is not int index || actorMoveLayer is null || getActorList(actorMoveLayer) is not IReadOnlyList<MapActorSnapshot> actors || index < 0 || index >= actors.Count || actors[index] is not MapActorSnapshot actor)
            return;
        if (IsRuntimeEditing)
        {
            if (actor.ParentRuntimeId is not null)
                return;
        }
        if (IsRuntimeEditing)
            grid = (grid.X - actorMoveOffset.X, grid.Y - actorMoveOffset.Y);
        if (tryGetActorPosition(actor, out int oldX, out int oldY) && oldX == grid.X && oldY == grid.Y)
            return;
        string actorId = IsRuntimeEditing ? movingRuntimeActorId ?? string.Empty : actor.Tag;
        if (editingContext is null || CurrentMapKey is null || actorId.Length == 0
            || !editingContext.MoveActor(CurrentMapKey, actorMoveLayer, actorId, grid.X, grid.Y))
            return;
        InvalidateVisual();
    }

    private void writeTileSelection((int X, int Y) grid)
    {
        int width = selectedTiles?.Width ?? 1;
        int height = selectedTiles?.Height ?? 1;
        writeTileRectangle(grid, (grid.X + width - 1, grid.Y + height - 1));
    }

    private void writeTileRectangle((int X, int Y) start, (int X, int Y) end)
    {
        if (!canEditMap || selectedLayerName is null || editingContext is null || CurrentMapKey is null
            || getLayer(selectedLayerName) is not MapLayerSnapshot layer || !tryGetBrushColumns(layer, out int columns))
            return;
        List<MapTileEdit> cells = [];
        int minX = Math.Min(start.X, end.X);
        int minY = Math.Min(start.Y, end.Y);
        int maxX = Math.Max(start.X, end.X);
        int maxY = Math.Max(start.Y, end.Y);
        for (int y = minY; y <= maxY; y++)
        for (int x = minX; x <= maxX; x++)
        {
            if (selectedTiles is { } tiles)
            {
                int px = (x - minX) % tiles.Width;
                int py = (y - minY) % tiles.Height;
                cells.Add(new MapTileEdit(x, y, tiles.OriginTileNumber + py * columns + px, null));
            }
            else
                cells.Add(new MapTileEdit(x, y, null, selectedAutoTileKey));
        }
        if (editingContext.PaintMapCells(CurrentMapKey, selectedLayerName, cells, selectedTiles?.TilesetKey) && tilePaintPointer is not null)
            tilePaintChanged = true;
    }

    private void pickTileAt((int X, int Y) grid)
    {
        tilePaintPointer = null;
        if (selectedLayerName is null || getLayer(selectedLayerName) is not MapLayerSnapshot layer)
            return;
        string? autoKey = layer.AutoTileAt(grid.X, grid.Y);
        if (!string.IsNullOrWhiteSpace(autoKey))
        {
            selectedAutoTileKey = autoKey;
            selectedTiles = null;
        }
        else if (layer.TileAt(grid.X, grid.Y) is int tile)
        {
            if (getTileset(layer.Tileset) is null)
                return;
            selectedTiles = new TileSelection(layer.Tileset, tile, 1, 1);
            selectedAutoTileKey = null;
        }
        else
        {
            selectedTiles = null;
            selectedAutoTileKey = null;
        }
        TileSelectionPicked?.Invoke(this, new TileSelectionChangedEventArgs(selectedTiles, selectedAutoTileKey));
        InvalidateVisual();
    }

    private void fillTileRegion((int X, int Y) start)
    {
        if (!canEditMap || selectedLayerName is null || editingContext is null || CurrentMapKey is null
            || getLayer(selectedLayerName) is not MapLayerSnapshot layer || !tryGetBrushColumns(layer, out int columns)
            || !tryGetMapSize(out int width, out int height)
            || start.X < 0 || start.Y < 0 || start.X >= width || start.Y >= height)
            return;
        bool[,] visited = new bool[height, width];
        Queue<(int X, int Y)> pending = new();
        List<MapTileEdit> cells = [];
        pending.Enqueue(start);
        while (pending.TryDequeue(out (int X, int Y) cell))
        {
            if (cell.X < 0 || cell.Y < 0 || cell.X >= width || cell.Y >= height || visited[cell.Y, cell.X])
                continue;
            visited[cell.Y, cell.X] = true;
            if (!layer.CellMatches(start.X, start.Y, cell.X, cell.Y))
                continue;
            if (selectedTiles is { } selection)
            {
                int x = ((cell.X - start.X) % selection.Width + selection.Width) % selection.Width;
                int y = ((cell.Y - start.Y) % selection.Height + selection.Height) % selection.Height;
                cells.Add(new MapTileEdit(cell.X, cell.Y, selection.OriginTileNumber + y * columns + x, null));
            }
            else
                cells.Add(new MapTileEdit(cell.X, cell.Y, null, selectedAutoTileKey));
            pending.Enqueue((cell.X - 1, cell.Y));
            pending.Enqueue((cell.X + 1, cell.Y));
            pending.Enqueue((cell.X, cell.Y - 1));
            pending.Enqueue((cell.X, cell.Y + 1));
        }
        if (editingContext.PaintMapCells(CurrentMapKey, selectedLayerName, cells, selectedTiles?.TilesetKey) && tilePaintPointer is not null)
            tilePaintChanged = true;
    }

    private void showEditFeedback(string key)
    {
        EditFeedbackRequested?.Invoke(this, LocaleService.Get(key));
    }

    private void placeActor(string reference, (int X, int Y) grid)
    {
        if (IsRuntimeEditing || !canEditMap || selectedLayerName is null || gameData is null || CurrentMapKey is null)
            return;
        int? index = gameData.Maps.AddMapActor(CurrentMapKey, selectedLayerName,
            reference, grid.X, grid.Y);
        if (index is not null)
            setSelectedActor(selectedLayerName, index, true);
    }

    private void pasteActor((int X, int Y) grid)
    {
        pasteSelectedActors(grid);
    }

    private void deleteSelectedActor()
    {
        if (!IsRuntimeEditing)
        {
            DeleteSelectedActors();
            return;
        }
        if (!canEditMap || selectedActorLayer is null || selectedActorIndex is null
            || getSelectedActor() is not MapActorSnapshot actor || editingContext is null || CurrentMapKey is null)
            return;
        string actorId = IsRuntimeEditing ? selectedRuntimeActorId ?? string.Empty : actor.Tag;
        if (actorId.Length != 0 && editingContext.DeleteActor(CurrentMapKey, selectedActorLayer, actorId))
            setSelectedActor(null, null, true);
        InvalidateVisual();
    }

    private void showActorContextMenu((int X, int Y) grid)
    {
        MapActorSnapshot? actor = getSelectedActor();
        string reference = actor?.Blueprint ?? string.Empty;
        if (IsRuntimeEditing && string.IsNullOrWhiteSpace(reference))
            reference = actor?.Type ?? string.Empty;
        MenuItem locate = new()
        {
            Header = LocaleService.Get("LOCATE_BLUEPRINT"),
            IsEnabled = gameData?.Blueprints.ContainsReference(reference) == true,
        };
        locate.Click += (_, _) => BlueprintLocateRequested?.Invoke(this, reference);
        MenuItem copy = new() { Header = LocaleService.Get("COPY"), IsEnabled = getSelectedActor() is not null };
        copy.Click += (_, _) => copySelectedActorToClipboard();
        MenuItem paste = new() { Header = LocaleService.Get("PASTE"), IsEnabled = !IsRuntimeEditing && canEditMap && actorGroupClipboard.Count != 0 && selectedLayerName is not null };
        paste.Click += (_, _) => pasteActor(grid);
        MenuItem delete = new() { Header = LocaleService.Get("DELETE"), IsEnabled = canEditMap && getSelectedActor() is not null };
        delete.Click += (_, _) => deleteSelectedActor();
        ContextMenu menu = new() { ItemsSource = new object[] { locate, new Separator(), copy, paste, delete } };
        menu.Open(this);
    }

    private Matrix createActorTransform(int gridX, int gridY, Vector translation, Vector scale, double rotation)
    {
        double displayScale = tileSize / (double)SourceTileSize;
        double radians = rotation * Math.PI / 180.0;
        double cos = Math.Cos(radians);
        double sin = Math.Sin(radians);
        double sx = scale.X * displayScale;
        double sy = scale.Y * displayScale;
        double m11 = cos * sx;
        double m12 = sin * sx;
        double m21 = -sin * sy;
        double m22 = cos * sy;
        Rect cell = getLocalTileRect(gridX, gridY);
        double offsetX = cell.X + translation.X * displayScale;
        double offsetY = cell.Y + translation.Y * displayScale;
        return new Matrix(m11, m12, m21, m22, offsetX, offsetY);
    }

    private void setSelectedActor(string? layerName, int? index, bool notify, bool force = false)
    {
        MapActorSnapshot? actor = null;
        if (layerName is not null && index is int actorIndex && getActorList(layerName) is IReadOnlyList<MapActorSnapshot> actors
            && actorIndex >= 0 && actorIndex < actors.Count)
            actor = actors[actorIndex];
        if (actor is null)
        {
            layerName = null;
            index = null;
        }
        if (!IsRuntimeEditing)
        {
            MapActorReference? reference = actor is null || layerName is null ? null : new(layerName, actor.Tag);
            setProjectActorSelection(reference is null ? [] : [reference], reference, reference, notify, force);
            return;
        }
        selectedActors.Clear();
        primarySelectedActor = null;
        ActorSelectionAnchor = null;
        bool changed = !string.Equals(selectedActorLayer, layerName, StringComparison.Ordinal) || selectedActorIndex != index;
        if (changed && (actorPropertyDrag is not null || propertyWheelTarget is not null))
            cancelMapGesture();
        selectedActorLayer = layerName;
        selectedActorIndex = index;
        selectedRuntimeActorId = IsRuntimeEditing ? actor?.RuntimeId : null;
        if (!notify || !changed && !force)
            return;
        ActorSelectionChanged?.Invoke(this, new ActorSelectionChangedEventArgs(
            CurrentMapKey ?? string.Empty,
            selectedActorLayer,
            selectedActorIndex,
            actor?.ToJson()));
    }

    private void copySelectedActorToClipboard()
    {
        CopySelectedActors();
    }

}
