#include "ValueReader.hpp"

#include <stdexcept>

namespace ludork::engine::ui_asset_runtime_impl {

void requireOnlyKeys(const RuntimeData::Map& values,
                     const std::unordered_set<std::string>& allowed,
                     const std::string& source) {
    for (const auto& [name, value] : values) {
        static_cast<void>(value);
        if (!allowed.contains(name)) {
            throw std::invalid_argument(source + " has unknown field " + name);
        }
    }
}

}  // namespace ludork::engine::ui_asset_runtime_impl
