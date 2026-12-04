#pragma once

#include <Save/SaveWriteRequest.hpp>

#include <condition_variable>
#include <exception>
#include <mutex>

struct SaveWriteRequest::Impl {
    std::mutex mutex;
    std::condition_variable completed;
    bool finished = false;
    int slot = 0;
    std::exception_ptr failure;
    std::optional<std::vector<std::uint8_t>> screenshot;
};
