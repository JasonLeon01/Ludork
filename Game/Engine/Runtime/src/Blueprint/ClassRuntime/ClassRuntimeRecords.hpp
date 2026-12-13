#pragma once

#include <Runtime/RuntimeValue.hpp>
#include <Runtime/TypeSchema.hpp>

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ludork::runtime::class_runtime_detail {

struct ClassRuntimeState {
    struct ClassRecord {
        struct InstanceAttributePlan {
            std::string name;
            RuntimeValue defaultValue;
            std::optional<TypeSchema> schema;
            std::string declaringModule;
            RuntimeValue componentType;
        };
        struct ConfigReference {
            std::string name;
            std::string config;
            std::string setting;
        };

        RuntimeHandle classType;
        RuntimeValue definition;
        RuntimeHandle parentClass;
        std::shared_ptr<const ClassRecord> parentRecord;
        RuntimeHandle parentInit;
        std::vector<InstanceAttributePlan> attributes;
        std::vector<ConfigReference> configReferences;
        RuntimeValue scriptTable;
        std::string scriptPath;
    };

    std::unordered_map<std::string, std::shared_ptr<ClassRecord>> records;
    std::unordered_map<std::string, std::string> classNames;
    std::unordered_set<std::string> resolving;
    RuntimeHandle configReferenceCache;
};

}  // namespace ludork::runtime::class_runtime_detail
