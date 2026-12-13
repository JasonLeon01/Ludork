#include <RuntimeProviders.hpp>

#include <EngineDataProviders.hpp>
#include <Runtime/RuntimeProviderFacade.hpp>

#include <utility>

void RuntimeProviders::installData(
    EngineDataProviders::CurveResolver curveResolver,
    EngineDataProviders::TextConfigResolver plainTextConfigResolver) {
    EngineDataProviders::install(std::move(curveResolver),
                                 std::move(plainTextConfigResolver));
}

void RuntimeProviders::installBlueprint(
    const RuntimeIdentityPtr& classDataByPath) {
    ludork::runtime::detail::installBlueprintRuntimeProviders(classDataByPath);
}

void RuntimeProviders::installConfig(const RuntimeIdentityPtr& configResolver) {
    ludork::runtime::detail::installConfigRuntimeProvider(configResolver);
}
