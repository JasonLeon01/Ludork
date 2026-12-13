#pragma once

#include <CoreMinimal.hpp>

#include <RuntimeApi.hpp>
#include <Runtime/RuntimeValue.hpp>
#include <optional>

struct ResolvedClass {
    RuntimeHandle classType;
    RuntimeValue classData;
};

class LUDORK_RUNTIME_API ClassRuntimeFacade {
public:
    ResolvedClass resolve(
        const std::string& classPath,
        const std::optional<std::string>& root = std::nullopt) const;
    RuntimeValue classData(const std::string& classPath) const;
    bool containsCached(const std::string& classPath) const;
    std::optional<std::string> findCachedPathByName(
        const std::string& className) const;
};

LUDORK_RUNTIME_API ClassRuntimeFacade& classRuntime();
