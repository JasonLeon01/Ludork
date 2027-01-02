#pragma once

#include <Runtime/RuntimeValue.hpp>

#include <LuaGlue/LuaGlue.hpp>

namespace ludork::runtime::detail {

inline bool isScalarData(const RuntimeValue& value) {
    const RuntimeData* data = value.getIf<RuntimeData>();
    return data != nullptr && data->getIf<RuntimeData::Array>() == nullptr &&
           data->getIf<RuntimeData::Map>() == nullptr;
}

RuntimeValue readRuntimeReference(const lua_glue::Object& value);

}  // namespace ludork::runtime::detail
