#include <Runtime/RuntimeProviderFacade.hpp>

#include "RuntimeProviderImpl.hpp"

RuntimeIdentityPtr RuntimeProviderFacade::blueprintClassData(
    const std::string& classPath) const {
    return ludork::runtime::detail::RuntimeProviderImpl::instance().classData(
        classPath);
}

std::string RuntimeProviderFacade::config(
    const std::string& configName, const std::string& settingName) const {
    return ludork::runtime::detail::RuntimeProviderImpl::instance().config(
        configName, settingName);
}

RuntimeProviderFacade& runtimeProviders() {
    static RuntimeProviderFacade providers;
    return providers;
}

namespace ludork::runtime::detail {

void installBlueprintRuntimeProviders(
    const RuntimeIdentityPtr& classDataByPath) {
    RuntimeProviderImpl::instance().installBlueprint(classDataByPath);
}

void installConfigRuntimeProvider(const RuntimeIdentityPtr& configResolver) {
    RuntimeProviderImpl::instance().installConfig(configResolver);
}

void clearRuntimeProviders() noexcept {
    RuntimeProviderImpl::instance().clear();
}

}  // namespace ludork::runtime::detail
