#pragma once

#include "FileBatchDataConversion.hpp"

#include <Runtime/RuntimeData.hpp>
#include <Gameplay/WorldTerrainLayer.hpp>
#include <RuntimeSession.hpp>

#include <chrono>
#include <cstddef>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace ludork::engine::file_batch_data_conversion_impl {

using TerrainLayers =
    std::unordered_map<std::string, std::shared_ptr<WorldTerrainLayer>>;

enum class AttachmentKind {
    Root,
    Array,
    Map,
};

struct Attachment {
    AttachmentKind kind = AttachmentKind::Root;
    ludork::standard::LuaRegistryReference parent;
    std::size_t index = 0;
    std::string key;
};

class IncrementalDataConversion final
    : public ludork::standard::FileBatchDataConverter {
public:
    IncrementalDataConversion(lua_State* state,
                              ludork::standard::FileBatchDataDisposal document,
                              std::shared_ptr<const RuntimeData> root,
                              std::shared_ptr<const TerrainLayers> terrain);

    ludork::standard::FileBatchDataStepResult step(
        lua_State* state, std::size_t maximumNodes,
        double maximumMilliseconds) override;

    ludork::standard::FileBatchDataDisposal clear() override;

private:
    using Clock = std::chrono::steady_clock;
    struct PendingFrame {
        const RuntimeData* value = nullptr;
        Attachment attachment;
    };

    struct ArrayFrame {
        const RuntimeData::Array* value = nullptr;
        std::size_t nextIndex = 0;
        ludork::standard::LuaRegistryReference output;
    };

    struct MapFrame {
        const RuntimeData::Map* value = nullptr;
        RuntimeData::Map::const_iterator next;
        ludork::standard::LuaRegistryReference output;
    };

    enum class AdvanceResult {
        Ready,
        Completed,
        BudgetExpired,
    };

    using ConversionFrame = std::variant<PendingFrame, ArrayFrame, MapFrame>;

    void requireSameRuntime(lua_State* state) const;

    AdvanceResult advanceToPending(Clock::time_point deadline);

    void processPending(lua_State* state);
    void publishNextTerrainLayer(lua_State* state);

    void attachTopValue(lua_State* state, const Attachment& attachment);

    void pushResult(lua_State* state) const;

    ludork::standard::FileBatchDataDisposal document_;
    std::shared_ptr<const RuntimeData> root_;
    std::shared_ptr<const TerrainLayers> terrain_;
    TerrainLayers::const_iterator nextTerrain_;
    ludork::standard::LuaRegistryReference holder_;
    std::vector<ConversionFrame> frames_;
    bool completed_ = false;
};

class RuntimeDataDataDocument final
    : public ludork::standard::FileBatchDataDocument {
public:
    RuntimeDataDataDocument(RuntimeData value, bool worldTerrain,
                            const std::atomic_bool& cancelled);

    ludork::standard::FileBatchDataConversion begin(
        lua_State* state) const override;

private:
    std::shared_ptr<const RuntimeData> value_;
    std::shared_ptr<const TerrainLayers> terrain_;
};

}  // namespace ludork::engine::file_batch_data_conversion_impl
