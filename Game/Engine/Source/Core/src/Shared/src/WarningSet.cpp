#include <CoreShared/WarningSet.hpp>

#include <iostream>
#include <mutex>

namespace ludork::engine {

void WarningSet::warnOnce(const std::string& key, const std::string& message) {
    {
        const std::lock_guard lock(mutex_);
        if (!keys_.insert(key).second) {
            return;
        }
    }
    const std::string line = message + '\n';
    static std::mutex outputMutex;
    const std::lock_guard outputLock(outputMutex);
    std::cerr << line;
}

void WarningSet::clear() noexcept {
    const std::lock_guard lock(mutex_);
    keys_.clear();
}

}  // namespace ludork::engine
