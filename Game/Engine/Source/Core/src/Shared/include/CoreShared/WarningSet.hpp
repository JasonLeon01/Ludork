#pragma once

#include <mutex>
#include <string>
#include <unordered_set>

namespace ludork::engine {

class WarningSet {
public:
    void warnOnce(const std::string& key, const std::string& message);
    void clear() noexcept;

private:
    std::mutex mutex_;
    std::unordered_set<std::string> keys_;
};

}  // namespace ludork::engine
