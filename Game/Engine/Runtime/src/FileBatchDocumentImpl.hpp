#pragma once

#include <Runtime/FileBatchDocument.hpp>
#include <RuntimeSession.hpp>

#include <chrono>
#include <cstddef>
#include <string>
#include <variant>
#include <vector>

namespace ludork::runtime {

class FileBatchDocument::ConversionImpl final
    : public ludork::standard::FileBatchDataConverter {
public:
    ConversionImpl(lua_State* state, const FileBatchDocument& document);

    ludork::standard::FileBatchDataStepResult step(
        lua_State* state, std::size_t maximumNodes,
        double maximumMilliseconds) override;

    ludork::standard::FileBatchDataDisposal clear() override;

private:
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
    void publishNextObject(lua_State* state);

    void attachTopValue(lua_State* state, const Attachment& attachment);

    void pushResult(lua_State* state) const;

    ludork::standard::FileBatchDataDisposal document_;
    const ObjectField* objects_;
    decltype(ObjectField::values)::const_iterator nextObject_;
    ludork::standard::LuaRegistryReference holder_;
    std::vector<ConversionFrame> frames_;
    bool completed_ = false;
};

}  // namespace ludork::runtime
