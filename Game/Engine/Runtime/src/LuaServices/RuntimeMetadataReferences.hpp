#pragma once

#include <Runtime/RuntimeValue.hpp>

namespace ludork::runtime::detail {

RuntimeHandle classAttributeReferences(const RuntimeValue& owner);
RuntimeValue::Map classConfigReferences(const RuntimeValue& owner);

}  // namespace ludork::runtime::detail
