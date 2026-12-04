#include <Runtime/FileBatchDocument.hpp>
#include "FileBatchDocumentImpl.hpp"
#include "LuaServices/RuntimeReferenceConversion.hpp"
#include <LuaGlue/LuaGlue.hpp>

#include <JsonRuntimeProtocol.hpp>
#include <Runtime/RuntimeReference.hpp>
#include <Runtime/RuntimeSession.hpp>

extern "C" {
#include <lua.h>
}

#include <chrono>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

namespace ludork::runtime {

namespace {

int checkedTableCapacity(std::size_t size) {
    if (size > static_cast<std::size_t>(INT_MAX)) {
        throw std::overflow_error(
            "file batch data container exceeds the Lua table capacity");
    }
    return static_cast<int>(size);
}

}  // namespace

FileBatchDocument::FileBatchDocument(RuntimeData value,
                                     std::optional<ObjectField> objects)
    : value_(std::move(value)), objects_(std::move(objects)) {}

standard::FileBatchDataConversion FileBatchDocument::begin(
    lua_State* state) const {
    standard::LuaExecutionScope execution(state);
    if (!execution.active()) {
        throw std::invalid_argument(
            "file batch data conversion requires its owning Lua VM");
    }
    RuntimeScope scope;
    return std::make_shared<ConversionImpl>(state, *this);
}

std::optional<RuntimeValue> FileBatchDocument::stepValue(
    const standard::FileBatchDataConversion& conversion,
    std::size_t maximumNodes, double maximumMilliseconds) {
    RuntimeScope scope;
    auto* state = scope.state();
    lua_glue::StackGuard guard(state);
    if (!conversion->step(state, maximumNodes, maximumMilliseconds).completed) {
        return std::nullopt;
    }
    return detail::readRuntimeReference(
        lua_glue::Read<lua_glue::Object>(state, -1));
}

FileBatchDocument::ConversionImpl::ConversionImpl(
    lua_State* state, const FileBatchDocument& document)
    : document_(document.shared_from_this()),
      objects_(document.objects_ ? &*document.objects_ : nullptr) {
    lua_createtable(state, objects_ ? 2 : 1, 0);
    if (objects_) {
        nextObject_ = objects_->values.begin();
        lua_createtable(state, 0,
                        checkedTableCapacity(objects_->values.size()));
        lua_rawseti(state, -2, 2);
    }
    holder_ = standard::LuaRegistryReference(state, -1);
    lua_pop(state, 1);
    if (!holder_) {
        throw std::runtime_error(
            "file batch data conversion could not retain its result");
    }
    frames_.emplace_back(PendingFrame{&document.value_, {}});
}

standard::FileBatchDataStepResult FileBatchDocument::ConversionImpl::step(
    lua_State* state, std::size_t maximumNodes, double maximumMilliseconds) {
    if (completed_) {
        throw std::runtime_error(
            "file batch data conversion is already complete");
    }
    if (state == nullptr || maximumNodes == 0 || !(maximumMilliseconds > 0.0)) {
        throw std::invalid_argument(
            "file batch data conversion step is invalid");
    }
    if (!standard::ownsRuntimeSessionExecution(holder_.state())) {
        throw std::runtime_error(
            "file batch data conversion requires its owning Lua VM logic "
            "thread");
    }
    RuntimeScope scope;
    requireSameRuntime(state);

    const Clock::time_point deadline =
        Clock::now() +
        std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double, std::milli>(maximumMilliseconds));
    standard::FileBatchDataStepResult result;
    while (result.processedNodes < maximumNodes) {
        if (objects_ && nextObject_ != objects_->values.end()) {
            publishNextObject(state);
            ++result.processedNodes;
            if (Clock::now() >= deadline) {
                return result;
            }
            continue;
        }
        const AdvanceResult advance = advanceToPending(deadline);
        if (advance == AdvanceResult::Completed) {
            pushResult(state);
            completed_ = true;
            result.completed = true;
            return result;
        }
        if (advance == AdvanceResult::BudgetExpired) {
            return result;
        }
        processPending(state);
        ++result.processedNodes;
        if (frames_.empty()) {
            pushResult(state);
            completed_ = true;
            result.completed = true;
            return result;
        }
        if (Clock::now() >= deadline) {
            return result;
        }
    }
    return result;
}

standard::FileBatchDataDisposal FileBatchDocument::ConversionImpl::clear() {
    frames_.clear();
    holder_ = {};
    completed_ = true;
    objects_ = nullptr;
    return std::move(document_);
}

void FileBatchDocument::ConversionImpl::requireSameRuntime(
    lua_State* state) const {
    if (!holder_.pushUnderExecutionScope(state)) {
        throw std::runtime_error(
            "file batch data conversion must run on its owning Lua VM "
            "logic thread");
    }
    lua_pop(state, 1);
}

FileBatchDocument::ConversionImpl::AdvanceResult
FileBatchDocument::ConversionImpl::advanceToPending(
    Clock::time_point deadline) {
    while (!frames_.empty()) {
        if (std::holds_alternative<PendingFrame>(frames_.back())) {
            return AdvanceResult::Ready;
        }
        if (ArrayFrame* frame = std::get_if<ArrayFrame>(&frames_.back())) {
            if (frame->nextIndex < frame->value->size()) {
                const std::size_t index = frame->nextIndex++;
                frames_.emplace_back(PendingFrame{
                    &(*frame->value)[index],
                    {AttachmentKind::Array, frame->output, index + 1, {}}});
                return AdvanceResult::Ready;
            }
        } else {
            MapFrame& mapFrame = std::get<MapFrame>(frames_.back());
            if (mapFrame.next != mapFrame.value->end()) {
                const RuntimeData::Map::const_iterator item = mapFrame.next++;
                frames_.emplace_back(PendingFrame{
                    &item->second,
                    {AttachmentKind::Map, mapFrame.output, 0, item->first}});
                return AdvanceResult::Ready;
            }
        }
        frames_.pop_back();
        if (Clock::now() >= deadline) {
            return AdvanceResult::BudgetExpired;
        }
    }
    return AdvanceResult::Completed;
}

void FileBatchDocument::ConversionImpl::processPending(lua_State* state) {
    PendingFrame frame = std::move(std::get<PendingFrame>(frames_.back()));
    frames_.pop_back();
    if (frame.value == nullptr) {
        throw std::runtime_error(
            "file batch data conversion encountered an invalid node");
    }

    frame.value->visit([&](const auto& value) {
        using Value = std::remove_cvref_t<decltype(value)>;
        if constexpr (std::is_same_v<Value, std::monostate>) {
            if (frame.attachment.kind == AttachmentKind::Map) {
                lua_getfield(state, LUA_REGISTRYINDEX,
                             standard::json_runtime::protocol::JSON_NULL_KEY);
                if (lua_isnil(state, -1)) {
                    lua_pop(state, 1);
                    throw std::runtime_error(
                        "Data null sentinel is unavailable");
                }
            } else {
                lua_pushnil(state);
            }
            attachTopValue(state, frame.attachment);
        } else if constexpr (std::is_same_v<Value, bool>) {
            lua_pushboolean(state, value ? 1 : 0);
            attachTopValue(state, frame.attachment);
        } else if constexpr (std::is_same_v<Value, std::int64_t>) {
            lua_pushinteger(state, static_cast<lua_Integer>(value));
            attachTopValue(state, frame.attachment);
        } else if constexpr (std::is_same_v<Value, double>) {
            lua_pushnumber(state, static_cast<lua_Number>(value));
            attachTopValue(state, frame.attachment);
        } else if constexpr (std::is_same_v<Value, std::string>) {
            lua_pushlstring(state, value.data(), value.size());
            attachTopValue(state, frame.attachment);
        } else if constexpr (std::is_same_v<Value, RuntimeData::Array>) {
            lua_createtable(state, checkedTableCapacity(value.size()), 1);
            lua_pushinteger(state, static_cast<lua_Integer>(value.size()));
            lua_setfield(state, -2, "n");
            standard::LuaRegistryReference output(state, -1);
            attachTopValue(state, frame.attachment);
            if (!value.empty()) {
                frames_.emplace_back(ArrayFrame{&value, 0, std::move(output)});
            }
        } else if constexpr (std::is_same_v<Value, RuntimeData::Map>) {
            lua_createtable(state, 0, checkedTableCapacity(value.size()));
            standard::LuaRegistryReference output(state, -1);
            attachTopValue(state, frame.attachment);
            if (!value.empty()) {
                frames_.emplace_back(
                    MapFrame{&value, value.begin(), std::move(output)});
            }
        } else {
            throw std::runtime_error(
                "file batch data conversion encountered an unsupported value");
        }
    });
}

void FileBatchDocument::ConversionImpl::attachTopValue(
    lua_State* state, const Attachment& attachment) {
    const standard::LuaRegistryReference* parent =
        attachment.kind == AttachmentKind::Root ? &holder_ : &attachment.parent;
    if (!parent->pushUnderExecutionScope(state)) {
        throw std::runtime_error(
            "file batch data conversion lost its Lua result table");
    }
    lua_insert(state, -2);
    if (attachment.kind == AttachmentKind::Map) {
        lua_pushlstring(state, attachment.key.data(), attachment.key.size());
        lua_insert(state, -2);
        lua_rawset(state, -3);
    } else {
        const std::size_t index =
            attachment.kind == AttachmentKind::Root ? 1 : attachment.index;
        lua_rawseti(state, -2, static_cast<lua_Integer>(index));
    }
    lua_pop(state, 1);
}

void FileBatchDocument::ConversionImpl::pushResult(lua_State* state) const {
    if (!holder_.pushUnderExecutionScope(state)) {
        throw std::runtime_error(
            "file batch data conversion lost its Lua result table");
    }
    lua_rawgeti(state, -1, 1);
    if (objects_) {
        lua_createtable(state, 0, 2);
        lua_insert(state, -2);
        lua_setfield(state, -2, "data");
        lua_rawgeti(state, -2, 2);
        lua_setfield(state, -2, objects_->name.c_str());
    }
    lua_remove(state, -2);
}

void FileBatchDocument::ConversionImpl::publishNextObject(lua_State* state) {
    if (!holder_.pushUnderExecutionScope(state)) {
        throw std::runtime_error(
            "file batch data conversion lost its object table");
    }
    lua_rawgeti(state, -1, 2);
    const auto& [name, object] = *nextObject_++;
    lua_pushlstring(state, name.data(), name.size());
    ludork::runtime::reference::pushValue(state, RuntimeValue(object));
    lua_rawset(state, -3);
    lua_pop(state, 2);
}

}  // namespace ludork::runtime
