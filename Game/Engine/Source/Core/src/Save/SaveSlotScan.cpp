#include "SaveSlotScan.hpp"
#include <BackgroundTask.hpp>
#include <Utf8Path.hpp>

#include <chrono>
#include <filesystem>
#include <optional>

namespace ludork::engine {

int SaveSlotScan::nextSlot() const {
    return firstEmpty ? firstEmpty : (oldest ? oldest : 1);
}

SaveSlotScan SaveSlotScan::run(int count,
                               const std::function<std::string(int)>& pathAt,
                               const std::function<bool()>& cancelled) {
    SaveSlotScan result;
    std::optional<std::filesystem::file_time_type> earliest;
    std::optional<std::filesystem::file_time_type> latest;
#ifdef __EMSCRIPTEN__
    auto sliceStart = std::chrono::steady_clock::now();
#endif
    for (int index = 0; index < count; ++index) {
#ifdef __EMSCRIPTEN__
        if (std::chrono::steady_clock::now() - sliceStart >=
            std::chrono::milliseconds(2)) {
            standard::BackgroundTask::yield();
            sliceStart = std::chrono::steady_clock::now();
        }
#endif
        if (cancelled && cancelled()) {
            return {};
        }
        const int slot = index + 1;
        const auto path = standard::pathFromUtf8(pathAt(slot));
        const auto status = std::filesystem::status(path);
        if (!std::filesystem::exists(status)) {
            if (!result.firstEmpty) {
                result.firstEmpty = slot;
            }
            continue;
        }
        if (!std::filesystem::is_regular_file(status)) {
            throw std::runtime_error("Save path is not a file: " +
                                     standard::pathToUtf8(path));
        }
        const auto modified = std::filesystem::last_write_time(path);
        if (!latest || modified > *latest) {
            latest = modified;
            result.latest = slot;
        }
        if (!earliest || modified < *earliest) {
            earliest = modified;
            result.oldest = slot;
        }
    }
    return result;
}

}  // namespace ludork::engine
