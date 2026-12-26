#pragma once

#include <LuaGlue/LuaGlue.hpp>
#include <StandardApi.hpp>

#include <cstddef>
#include <limits>
#include <vector>

namespace ludork::standard::container_runtime {

struct ContainerContents {
    enum class Kind {
        None,
        List,
        Tuple,
        Dict
    };
    Kind kind = Kind::None;
    std::size_t length{};
    std::size_t next{};
    std::vector<lua_glue::Object> children;
};

LUDORK_STANDARD_API ContainerContents
readContainer(const lua_glue::Object& value,
              std::size_t limit = std::numeric_limits<std::size_t>::max(),
              std::size_t cursor = 0);

}  // namespace ludork::standard::container_runtime
