WORKER_VERSION = 1
WORKER_READY = "ready"
WORKER_NATIVE_CHECK = "native-check"
WORKER_UI_MANIFEST = "ui-manifest"
WORKER_PREVIEW = "preview"
WORKER_UNCHANGED = "unchanged"
WORKER_BUILDING = "building"
WORKER_MISSING = "missing"
WORKER_INVALID = "invalid"

WORKER = {
    "WorkerVersion": WORKER_VERSION,
    "WorkerUnchanged": WORKER_UNCHANGED,
    "WorkerBuilding": WORKER_BUILDING,
    "WorkerMissing": WORKER_MISSING,
    "WorkerInvalid": WORKER_INVALID,
    "WorkerReady": WORKER_READY,
    "WorkerNativeCheck": WORKER_NATIVE_CHECK,
    "WorkerUiManifest": WORKER_UI_MANIFEST,
    "WorkerPreview": WORKER_PREVIEW,
}

LIVE_DEBUG_RESPONSE_BYTES = 32 * 1024 * 1024
LIVE_DEBUG_CHUNK_BYTES = 8 * 1024
# Splitting before a UTF-8 code point can move a non-final boundary back by three bytes.
LIVE_DEBUG_MIN_NONFINAL_BYTES = LIVE_DEBUG_CHUNK_BYTES - 3

BRIDGE = {
    "BridgeVersion": 1,
    "BridgeMessageBytes": 64 * 1024,
    "BridgeOutputBytes": 1024 * 1024,
    "BridgeInputBatch": 128,
    "LiveDebugChunkBytes": LIVE_DEBUG_CHUNK_BYTES,
    "LiveDebugMinNonfinalBytes": LIVE_DEBUG_MIN_NONFINAL_BYTES,
    "LiveDebugResponseBytes": LIVE_DEBUG_RESPONSE_BYTES,
    "LiveDebugQueueBytes": 32 * 1024 * 1024,
    "LiveDebugIdentifierBytes": 128,
    "LiveDebugMaxChunks": 1 + (LIVE_DEBUG_RESPONSE_BYTES - 1) // LIVE_DEBUG_MIN_NONFINAL_BYTES,
    "BridgeTextBegin": "begin",
    "BridgeTextUpdate": "update",
    "BridgeTextEnd": "end",
    "BridgeReady": "ready",
    "BridgeCommand": "command",
    "BridgePerformanceMonitor": "performanceMonitor",
    "BridgeControl": "control",
    "BridgeInput": "input",
    "BridgeShutdown": "shutdown",
    "BridgeTextInput": "textInput",
    "BridgeLiveDebug": "liveDebug",
}

PROFILER = {
    "ProfilerVersion": 1,
    "ProfilerDeviceVersion": 1,
    "ProfilerDevicePayloadBytes": 1024 * 1024,
    "ProfilerDevicePortBase": 40000,
    "ProfilerDevicePortCount": 20000,
    "ProfilerPrefix": "__LUDORK_PERF__:",
    "ProfilerSampleFrames": 30,
    "ProfilerMaxLogicTicks": 256,
    "ProfilerTextureUpload": "textureUpload",
    "ProfilerTextureStreaming": "textureStreaming",
}

UI_REGISTRY_VERSION = 1

PREVIEW = {
    "UiRegistryVersion": UI_REGISTRY_VERSION,
    "PreviewVersion": 1,
    "PreviewMessageBytes": 64 * 1024 * 1024,
    "PreviewHandshake": "handshake",
    "PreviewError": "error",
    "PreviewCloseMap": "closeMap",
    "PreviewMapClosed": "mapClosed",
    "PreviewRenderMap": "renderMap",
    "PreviewMapFrame": "mapFrame",
    "PreviewDescribeMaterials": "describeMaterials",
    "PreviewMaterialDescription": "materialDescription",
    "PreviewRenderMaterial": "renderMaterial",
    "PreviewMaterialFrame": "materialFrame",
    "PreviewRender": "render",
    "PreviewFrame": "frame",
    "PreviewHitTest": "hitTest",
    "PreviewResolveReparent": "resolveReparent",
    "PreviewReparentSlot": "reparentSlot",
    "PreviewRenderActorBatch": "renderActorBatch",
    "PreviewActorFrame": "actorFrame",
    "PreviewRenderParticle": "renderParticle",
    "PreviewParticleFrame": "particleFrame",
    "PreviewParticleStale": "particleStale",
    "PreviewParticleClosed": "particleClosed",
    "PreviewRenderSubtitle": "renderSubtitle",
    "PreviewSubtitleFrame": "subtitleFrame",
    "PreviewSubtitleStale": "subtitleStale",
    "PreviewSubtitleClosed": "subtitleClosed",
    "PreviewClose": "close",
    "PreviewLoad": "load",
    "PreviewSeek": "seek",
    "PreviewAdvance": "advance",
    "PreviewReset": "reset",
    "PreviewStop": "stop",
    "PreviewPause": "pause",
    "PreviewPlay": "play",
}

NATIVE = BRIDGE | PROFILER | PREVIEW
