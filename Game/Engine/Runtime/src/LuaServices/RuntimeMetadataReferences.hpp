#pragma once

#include <Runtime/RuntimeValue.hpp>

namespace ludork::runtime::detail {

RuntimeValue::Map classConfigReferences(const RuntimeValue& owner);

}  // namespace ludork::runtime::detail
