#include <GlobalFunctions/Components.hpp>

#include <Runtime/Components/ComponentRuntime.hpp>

RuntimeValue::Array getComponentDefinitions(const RuntimeValue& classType,
                                            bool includeAttributes) {
    return ludork::runtime::components::getComponentDefinitions(
        classType, includeAttributes);
}
