#pragma once

#include <Runtime/RuntimeIdentity.hpp>
#include <Runtime/StrictFunction.hpp>

#include <memory>
#include <mutex>
#include <string>

namespace ludork::runtime::detail {

class RuntimeProviderImpl {
public:
    using ClassDataResolver = RuntimeIdentityPtr(const std::string&);
    using ConfigResolver = std::string(const std::string&, const std::string&);

    static RuntimeProviderImpl& instance();

    void installBlueprint(const RuntimeIdentityPtr& classDataByPath);
    void installConfig(const RuntimeIdentityPtr& configResolver);
    void clear() noexcept;

    RuntimeIdentityPtr classData(const std::string& classPath) const;
    std::string config(const std::string& configName,
                       const std::string& settingName) const;

private:
    mutable std::mutex mutex_;
    StrictFunction<ClassDataResolver> classData_;
    StrictFunction<ConfigResolver> config_;
};

}  // namespace ludork::runtime::detail
