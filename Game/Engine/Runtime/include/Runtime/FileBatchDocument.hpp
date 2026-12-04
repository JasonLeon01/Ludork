#pragma once

#include <FileBatchData.hpp>
#include <Runtime/RuntimeData.hpp>
#include <Runtime/RuntimeValue.hpp>
#include <RuntimeApi.hpp>

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

class RuntimeObject;

namespace ludork::runtime {

class LUDORK_RUNTIME_API FileBatchDocument final
    : public standard::FileBatchDataDocument {
public:
    struct ObjectField {
        std::string name;
        std::unordered_map<std::string, std::shared_ptr<RuntimeObject>> values;
    };

    explicit FileBatchDocument(RuntimeData value,
                               std::optional<ObjectField> objects = {});
    standard::FileBatchDataConversion begin(lua_State* state) const override;

    /// Step a conversion on the logic thread, retaining the completed Lua
    /// result without copying it.
    static std::optional<RuntimeValue> stepValue(
        const standard::FileBatchDataConversion& conversion,
        std::size_t maximumNodes, double maximumMilliseconds);

private:
    class ConversionImpl;
    RuntimeData value_;
    std::optional<ObjectField> objects_;
};

}  // namespace ludork::runtime
