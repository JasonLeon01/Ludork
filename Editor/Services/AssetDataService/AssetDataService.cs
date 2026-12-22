using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed partial class AssetDataService
{
    private readonly ProjectDataStore store;
    private readonly EditorDocumentCollection tilesetDocuments;
    private readonly EditorDocumentCollection autoTileDocuments;
    private readonly EditorDocumentCollection animationDocuments;
    private readonly EditorDocumentCollection particleDocuments;
    private readonly EditorDocumentCollection materialDocuments;
    private readonly EditorDocumentCollection curveDocuments;
    private readonly EditorDocumentCollection textConfigDocuments;

    internal AssetDataService(ProjectDataStore store, EditorDocumentCollection tilesetDocuments, EditorDocumentCollection autoTileDocuments, EditorDocumentCollection animationDocuments, EditorDocumentCollection particleDocuments, EditorDocumentCollection curveDocuments, EditorDocumentCollection textConfigDocuments, EditorDocumentCollection materialDocuments)
    {
        this.store = store;
        this.tilesetDocuments = tilesetDocuments;
        this.autoTileDocuments = autoTileDocuments;
        this.animationDocuments = animationDocuments;
        this.particleDocuments = particleDocuments;
        this.curveDocuments = curveDocuments;
        this.textConfigDocuments = textConfigDocuments;
        this.materialDocuments = materialDocuments;

    }

    public IReadOnlyDictionary<string, MaterialSnapshot> MaterialsData => SnapshotJson.FromDictionary(materialDocuments, value => new MaterialSnapshot(value));

    public IReadOnlyDictionary<string, TilesetSnapshot> TilesetData => SnapshotJson.FromDictionary(tilesetDocuments, value => new TilesetSnapshot(value));

    public IReadOnlyDictionary<string, TilesetSnapshot> AutoTileData => SnapshotJson.FromDictionary(autoTileDocuments, value => new TilesetSnapshot(value));

    public IReadOnlyDictionary<string, AnimationSnapshot> AnimationsData => SnapshotJson.FromDictionary(animationDocuments, value => new AnimationSnapshot(value));

    public IReadOnlyDictionary<string, ParticleSnapshot> ParticlesData => SnapshotJson.FromDictionary(particleDocuments, value => new ParticleSnapshot(value));

    public IReadOnlyDictionary<string, CurveSnapshot> CurvesData => SnapshotJson.FromDictionary(curveDocuments, value => new CurveSnapshot(value));

    public IReadOnlyDictionary<string, TextConfigSnapshot> TextConfigsData => SnapshotJson.FromDictionary(textConfigDocuments, value => new TextConfigSnapshot(value));

}
