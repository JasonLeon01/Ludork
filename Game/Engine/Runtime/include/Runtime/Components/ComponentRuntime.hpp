#pragma once

#include <Runtime/RuntimeValue.hpp>
#include <RuntimeApi.hpp>

namespace ludork::runtime::components {

bool registerBlueprintComponents(const RuntimeValue& classType,
                                 const RuntimeValue& parentClass,
                                 const RuntimeValue& components,
                                 const RuntimeValue& overrides);

LUDORK_RUNTIME_API RuntimeValue::Array getComponentDefinitions(
    const RuntimeValue& classType, bool includeAttributes = true);

}  // namespace ludork::runtime::components
