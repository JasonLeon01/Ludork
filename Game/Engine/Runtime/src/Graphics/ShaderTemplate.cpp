#include <Runtime/Graphics/ShaderTemplate.hpp>

#include <algorithm>
#include <stdexcept>
#include <vector>

namespace ludork::runtime::graphics {

std::string expandShader(
    std::string_view source,
    std::initializer_list<std::pair<std::string_view, std::string_view>>
        replacements) {
    struct Edit {
        std::size_t offset;
        std::size_t length;
        std::string_view value;
    };
    std::vector<Edit> edits;
    edits.reserve(replacements.size());
    std::size_t size = source.size();
    for (const auto& [marker, value] : replacements) {
        auto position = source.find(marker);
        if (marker.empty() || position == std::string_view::npos) {
            throw std::invalid_argument("Missing shader template marker: " +
                                        std::string(marker));
        }
        do {
            edits.push_back({position, marker.size(), value});
            size = size - marker.size() + value.size();
            position = source.find(marker, position + marker.size());
        } while (position != std::string_view::npos);
    }
    std::sort(edits.begin(), edits.end(),
              [](const Edit& left, const Edit& right) {
                  return left.offset < right.offset;
              });
    std::string result;
    result.reserve(size);
    std::size_t cursor = 0;
    for (const auto& edit : edits) {
        if (edit.offset < cursor) {
            throw std::invalid_argument("Overlapping shader template markers");
        }
        result.append(source.substr(cursor, edit.offset - cursor));
        result.append(edit.value);
        cursor = edit.offset + edit.length;
    }
    result.append(source.substr(cursor));
    return result;
}

}  // namespace ludork::runtime::graphics
