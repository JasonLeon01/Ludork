#pragma once

#include <CoreMinimal.hpp>

BIND_FUNCTION_GROUP(name = "Components")

BIND_FUNCTION(metadata = false)
RuntimeValue::Array getComponentDefinitions(const RuntimeValue& classType,
                                            bool includeAttributes = true);
