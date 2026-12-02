#pragma once
#include <Graphics/TilemapGraphics.hpp>
#include <BatchWorkerPool.hpp>
#include "TilemapGraphics/ChunkMeshImpl.hpp"

struct TileLayerGraphics::Impl {
    using Mesh = ludork::engine::tilemap_graphics_impl::ChunkMeshImpl;
    struct PendingChunk {
        std::shared_ptr<Mesh> mesh;
        std::shared_ptr<ludork::standard::BatchWorkerPool::Task> task;
    };
    std::shared_ptr<const Mesh::Resources> resources;
    std::unordered_map<std::size_t, PendingChunk> pending;
    ludork::standard::BatchWorkerPool pool;
    void cancel(std::size_t index);
    void cancelAll();
};
