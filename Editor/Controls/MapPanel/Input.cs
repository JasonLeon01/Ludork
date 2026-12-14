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
using Ludork.Views.Utils;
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
    protected override Size MeasureOverride(Size availableSize)
    {
        if (!tryGetMapSize(out int mapWidth, out int mapHeight))
            return new Size(0, 0);
        return new Size(snapToDevicePixel(mapWidth * tileSize), snapToDevicePixel(mapHeight * tileSize));
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs e)
    {
        base.OnAttachedToVisualTree(e);
        if (previewService is not null)
        {
            previewService.MapPreviews.Invalidated -= onNativePreviewInvalidated;
            previewService.MapPreviews.Invalidated += onNativePreviewInvalidated;
            previewService.MapPreviews.OptionsChanged -= onNativeFrameChanged;
            previewService.MapPreviews.OptionsChanged += onNativeFrameChanged;
        }
        if (editingContext is not null)
        {
            editingContext.Changed -= onMapDataChanged;
            editingContext.Changed += onMapDataChanged;
        }
        LayoutUpdated += onLayoutUpdated;
        bindHostScrollViewer(this.FindAncestorOfType<ScrollViewer>());
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e)
    {
        CancelInteractions();
        if (nativePreview is not null)
            nativePreview.IsActive = false;
        LayoutUpdated -= onLayoutUpdated;
        pendingMapZoomAnchor.Clear();
        bindHostScrollViewer(null);
        base.OnDetachedFromVisualTree(e);
    }

    public override void Render(DrawingContext context)
    {
        if (CurrentMapDocument is null || gameData is null || !tryGetMapSize(out int mapWidth, out int mapHeight))
            return;

        Rect mapRect = getMapRect(mapWidth, mapHeight);
        Rect visibleMapRect = getVisibleLocalMapRect(mapRect);
        if (visibleMapRect.Width <= 0 || visibleMapRect.Height <= 0)
            return;
        using IDisposable? resolutionBatch = previewService is not null
            && (actorRenderStatesDirty || nativeScene is null || nativeContentRevision != previewService.MapPreviews.ContentRevision)
                ? previewService.BeginResolutionBatch() : null;
        ensureRenderCaches(mapWidth, mapHeight, visibleMapRect);
        using (context.PushClip(mapRect))
        using (context.PushTransform(Matrix.CreateTranslation(mapRect.X, mapRect.Y)))
        {
            drawCheckerboard(context);
            drawNativeMap(context, visibleMapRect);
            foreach (string layerName in CurrentMapDocument.LayerOrder)
                if (getLayer(layerName) is MapLayerSnapshot layer && isLayerVisible(layer))
                    drawActorHelpers(context, layerName);
            drawHoverAndPlacement(context);
            drawSelectedActors(context);
        }
    }

    protected override void OnPointerPressed(PointerPressedEventArgs args)
    {
        base.OnPointerPressed(args);
        Focus();
        cancelMapGesture();
        if (CurrentMapDocument is null || gameData is null || !tryGetMapSize(out int width, out int height))
            return;

        PointerPoint point = args.GetCurrentPoint(this);
        Point position = point.Position;
        if (getGridPosition(position, width, height) is not { } grid)
            return;
        hoverGrid = grid;
        if (EditMode == MapEditMode.Actor)
        {
            handleActorPointerPressed(args, grid);
            return;
        }

        if (selectedLayerName is null || !point.Properties.IsLeftButtonPressed && !point.Properties.IsRightButtonPressed)
            return;
        if (point.Properties.IsRightButtonPressed)
        {
            pickTileAt(grid);
            args.Handled = true;
            return;
        }
        if (!canEditMap)
        {
            showEditFeedback("LAYER_NOT_EDITABLE");
            args.Handled = true;
            return;
        }
        if (getLayer(selectedLayerName) is not { Visible: true } layer)
            return;
        if (!matchesTileset(layer))
        {
            showEditFeedback(IsRuntimeEditing ? "LIVE_DEBUG_TILESET_MISMATCH" : "LAYER_TILESET_MISMATCH");
            args.Handled = true;
            return;
        }
        if (!IsRuntimeEditing)
        {
            mapEditGesture = gameData.BeginHistoryGesture();
            tilePaintPointer = args.Pointer;
        }
        if (args.KeyModifiers.HasFlag(KeyModifiers.Alt))
        {
            capturePointer(args.Pointer);
            fillTileRegion(grid);
            args.Handled = true;
            return;
        }
        if (args.KeyModifiers.HasFlag(KeyModifiers.Shift))
        {
            rectangleStart = grid;
            capturePointer(args.Pointer);
            args.Handled = true;
            return;
        }
        tileBrushDragging = true;
        capturePointer(args.Pointer);
        writeTileSelection(grid);
        args.Handled = true;
    }

    private void onContextRequested(object? sender, ContextRequestedEventArgs args)
    {
        if (CurrentMapDocument is null || gameData is null
            || !tryGetMapSize(out int width, out int height)
            || !args.TryGetPosition(this, out Point position))
        {
            return;
        }
        if (getGridPosition(position, width, height) is { } grid)
        {
            if (EditMode == MapEditMode.Actor && selectedLayerName is not null)
            {
                int? hit = getMapDisplayPosition(position, out int mapWidth, out int mapHeight) is { } mapPosition
                    ? hitTestActor(selectedLayerName, mapPosition)
                    : null;
                (string Layer, int Index)? target = resolveMapActorHit(selectedLayerName, hit);
                MapActorReference? reference = target is { } actorTarget && getActorList(actorTarget.Layer)?[actorTarget.Index] is MapActorSnapshot actor
                    ? new(actorTarget.Layer, actor.Tag) : null;
                if (IsRuntimeEditing || reference is null || !selectedActors.Contains(reference))
                    setSelectedActor(target?.Layer, target?.Index, true);
                showActorContextMenu(grid);
            }
            else if (EditMode == MapEditMode.Tile && selectedLayerName is not null
                && EditorContextMenuBehavior.IsMixedButtonRequest(args))
                pickTileAt(grid);
        }
        args.Handled = true;
        InvalidateVisual();
    }

    protected override void OnPointerMoved(PointerEventArgs args)
    {
        base.OnPointerMoved(args);
        if (args.GetCurrentPoint(this).Properties.IsRightButtonPressed)
            tilePaintPointer = null;
        if (CurrentMapDocument is null || !tryGetMapSize(out int width, out int height))
            return;
        Point position = args.GetPosition(this);
        if (!IsRuntimeEditing && actorPointerGesture is not null)
        {
            updateProjectActorGesture(args);
            return;
        }
        if (actorPropertyDrag is not null)
        {
            updateActorPropertyDrag(position);
            args.Handled = true;
            return;
        }
        (int X, int Y)? grid = getGridPosition(position, width, height);
        if (grid != hoverGrid)
        {
            hoverGrid = grid;
            InvalidateVisual();
        }
        if (grid is null)
            return;
        if (EditMode == MapEditMode.Actor)
        {
            moveSelectedActor(grid.Value);
            return;
        }
        if (tileBrushDragging && args.GetCurrentPoint(this).Properties.IsLeftButtonPressed && rectangleStart is null)
            writeTileSelection(grid.Value);
    }

    protected override void OnPointerReleased(PointerReleasedEventArgs args)
    {
        base.OnPointerReleased(args);
        MapActorReference? committedActor = !IsRuntimeEditing && EditMode == MapEditMode.Actor
            && args.InitialPressMouseButton == MouseButton.Left && actorPointerGesture is { Ignored: false } gesture
            ? gesture.Hit : null;
        if (!IsRuntimeEditing && args.InitialPressMouseButton == MouseButton.Left)
            completeProjectActorGesture();
        actorPointerGesture = null;
        if (CurrentMapDocument is not null && tryGetMapSize(out int width, out int height))
        {
            (int X, int Y)? grid = getGridPosition(args.GetPosition(this), width, height);
            if (EditMode == MapEditMode.Tile && rectangleStart is not null && grid is not null)
                writeTileRectangle(rectangleStart.Value, grid.Value);
        }
        rectangleStart = null;
        tileBrushDragging = false;
        actorMoveIndex = null;
        actorMoveLayer = null;
        movingRuntimeActorId = null;
        actorPropertyDrag = null;
        bool tilePaintCommitted = tilePaintChanged && ReferenceEquals(tilePaintPointer, args.Pointer)
            && args.InitialPressMouseButton == MouseButton.Left
            && !args.GetCurrentPoint(this).Properties.IsRightButtonPressed
            && EditMode == MapEditMode.Tile && !IsRuntimeEditing && canEditMap
            && selectedLayerName is not null && getLayer(selectedLayerName) is { Visible: true };
        endMapGesture();
        args.Pointer.Capture(null);
        capturedPointer = null;
        InvalidateVisual();
        if (committedActor is not null && selectedActors.Count == 1 && selectedActors[0] == committedActor)
            ActorSelectionCommitted?.Invoke(this, EventArgs.Empty);
        if (tilePaintCommitted)
            TilePaintCommitted?.Invoke(this, EventArgs.Empty);
    }

    protected override void OnPointerCaptureLost(PointerCaptureLostEventArgs args)
    {
        actorPointerGesture = null;
        actorPropertyDrag = null;
        endMapGesture();
        tileBrushDragging = false;
        actorMoveIndex = null;
        actorMoveLayer = null;
        movingRuntimeActorId = null;
        capturedPointer = null;
        rectangleStart = null;
        base.OnPointerCaptureLost(args);
    }

    protected override void OnPointerExited(PointerEventArgs args)
    {
        base.OnPointerExited(args);
        if (!tileBrushDragging
            && rectangleStart is null
            && actorPropertyDrag is null
            && actorPointerGesture is null
            && actorMoveIndex is null)
        {
            hoverGrid = null;
            InvalidateVisual();
        }
    }

    protected override void OnKeyDown(KeyEventArgs args)
    {
        base.OnKeyDown(args);
        if (args.Key == Key.Escape && args.KeyModifiers == KeyModifiers.None && pendingActor is not null)
        {
            setPendingActor(null);
            PendingActorCancelled?.Invoke(this, EventArgs.Empty);
            args.Handled = true;
            return;
        }
        bool primary = EditorShortcuts.HasPrimaryModifier(args.KeyModifiers);
        if (primary && args.Key == Key.C && EditMode == MapEditMode.Actor)
        {
            copySelectedActorToClipboard();
            args.Handled = true;
            return;
        }
        if (primary && args.Key == Key.V && EditMode == MapEditMode.Actor && hoverGrid is { } pasteGrid)
        {
            pasteActor(pasteGrid);
            args.Handled = true;
            return;
        }
        if (args.Key is Key.Delete or Key.Back && EditMode == MapEditMode.Actor)
        {
            deleteSelectedActor();
            args.Handled = true;
            return;
        }
    }

    protected override void OnPointerWheelChanged(PointerWheelEventArgs args)
    {
        base.OnPointerWheelChanged(args);
        if (zoomInput.ShouldSuppressWheel())
        {
            args.Handled = true;
            return;
        }
        if (tryAdjustSelectedProperty(args.KeyModifiers, Math.Pow(1.1, args.Delta.Y), args.Delta.Y * ActorRotationWheelStep))
        {
            args.Handled = true;
            return;
        }
        if (propertyWheelTarget is not null)
            endMapGesture();
        if (!EditorZoomInput.ShouldZoomWheel(args.KeyModifiers, true))
            return;
        int steps = args.Delta.Y > 0 ? 1 : args.Delta.Y < 0 ? -1 : 0;
        if (steps == 0)
            return;
        setTileSize(
            Math.Clamp(tileSize + steps * TileSizeStep, MinTileSize, MaxTileSize),
            args.GetPosition(this),
            getZoomViewportPoint(args));
        args.Handled = true;
    }

    private void onPointerTouchPadGestureMagnify(
        object? sender,
        PointerDeltaEventArgs args)
    {
        if (!EditorZoomInput.IsMacOS)
            return;
        zoomInput.MarkMagnify();
        if (tryAdjustSelectedProperty(args.KeyModifiers, EditorZoomInput.GetMagnifyFactor(args.Delta.Y),
                args.Delta.Y * ActorRotationMagnifyDegrees))
        {
            args.Handled = true;
            return;
        }
        if (propertyWheelTarget is not null)
            endMapGesture();
        double nextTileSize = EditorZoomInput.ScaleByFactor(
            continuousTileSize,
            EditorZoomInput.GetMagnifyFactor(args.Delta.Y),
            MinTileSize,
            MaxTileSize);
        setTileSize(
            nextTileSize,
            args.GetPosition(this),
            getZoomViewportPoint(args));
        args.Handled = true;
    }

    private Point getZoomViewportPoint(PointerEventArgs args)
    {
        return hostScrollViewer is null
            ? args.GetPosition(this)
            : args.GetPosition(hostScrollViewer);
    }

    private void setTileSize(
        double nextContinuousTileSize,
        Point contentPoint,
        Point viewportPoint)
    {
        continuousTileSize = Math.Clamp(
            nextContinuousTileSize,
            MinTileSize,
            MaxTileSize);
        int nextTileSize = Math.Clamp(
            (int)Math.Round(
                continuousTileSize,
                MidpointRounding.AwayFromZero),
            MinTileSize,
            MaxTileSize);
        if (nextTileSize == tileSize)
            return;
        if (tryGetMapSize(out int mapWidth, out int mapHeight))
        {
            Rect mapRect = getMapRect(mapWidth, mapHeight);
            pendingMapZoomAnchor.Capture(contentPoint, viewportPoint, mapRect.Position, tileSize);
        }
        else
        {
            pendingMapZoomAnchor.Clear();
        }
        tileSize = nextTileSize;
        disposeMapRenderCaches();
        InvalidateMeasure();
        InvalidateVisual();
    }

    private void onLayoutUpdated(object? sender, EventArgs args)
    {
        if (!pendingMapZoomAnchor.IsPending)
            return;
        applyMapZoomAnchor();
    }

    private void applyMapZoomAnchor()
    {
        if (!tryGetMapSize(out int mapWidth, out int mapHeight))
        {
            pendingMapZoomAnchor.Clear();
            return;
        }
        pendingMapZoomAnchor.Apply(hostScrollViewer, getMapRect(mapWidth, mapHeight).Position, tileSize);
    }

}
