#pragma once

#include <Save/SaveWriteRequest.hpp>

#include <BackgroundTask.hpp>
#include <exception>
#include <mutex>

struct SaveWriteRequest::Impl {
    std::mutex mutex;
    ludork::standard::BackgroundTask::Condition completed;
    bool finished = false;
    int slot = 0;
    std::exception_ptr failure;
    std::optional<std::vector<std::uint8_t>> screenshot;
};
