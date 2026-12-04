#pragma once

#include <functional>
#include <string>

namespace ludork::engine {

struct SaveSlotScan {
    int latest = 0;
    int firstEmpty = 0;
    int oldest = 0;

    int nextSlot() const;
    static SaveSlotScan run(int count,
                            const std::function<std::string(int)>& pathAt,
                            const std::function<bool()>& cancelled = {});
};

}  // namespace ludork::engine
