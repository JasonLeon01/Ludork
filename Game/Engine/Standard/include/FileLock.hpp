#pragma once

#include <StandardApi.hpp>

#include <atomic>
#include <cstdint>
#include <filesystem>

namespace ludork::standard {

class LUDORK_STANDARD_API FileLock {
public:
    FileLock(const std::filesystem::path& path, const std::atomic<bool>& stop);
    ~FileLock();
    FileLock(const FileLock&) = delete;
    FileLock& operator=(const FileLock&) = delete;

private:
    std::intptr_t handle_ = -1;
#ifdef __EMSCRIPTEN__
    std::filesystem::path webKey_;
#endif
};

}  // namespace ludork::standard
