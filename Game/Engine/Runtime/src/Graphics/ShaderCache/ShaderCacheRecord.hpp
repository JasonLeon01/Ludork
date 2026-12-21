#pragma once

#include <Runtime/StructuredArchive.hpp>

#include <string>

namespace ludork::runtime::graphics::cache_record {

template <typename T>
inline const T* find(const RuntimeData& record, const std::string& name) {
    if (const auto* fields = record.getIf<RuntimeData::Map>()) {
        return StructuredArchive::Reader(*fields, "Shader cache")
            .findAs<T>(name);
    }
    return nullptr;
}

inline const RuntimeData& field(const RuntimeData& record,
                                const std::string& name) {
    static const RuntimeData missing;
    const auto* value = find<RuntimeData>(record, name);
    return value ? *value : missing;
}

inline const std::string& text(const RuntimeData& record,
                               const std::string& name) {
    static const std::string empty;
    const auto* value = find<std::string>(record, name);
    return value ? *value : empty;
}

}  // namespace ludork::runtime::graphics::cache_record
