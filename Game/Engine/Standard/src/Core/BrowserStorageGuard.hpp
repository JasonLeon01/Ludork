#pragma once

#include <filesystem>

namespace ludork::standard::detail {

class BrowserStorageGuard {
public:
    BrowserStorageGuard();
    ~BrowserStorageGuard();
    BrowserStorageGuard(const BrowserStorageGuard&) = delete;
    BrowserStorageGuard& operator=(const BrowserStorageGuard&) = delete;

    void persistFile(const std::filesystem::path& path) const;
};

}  // namespace ludork::standard::detail
