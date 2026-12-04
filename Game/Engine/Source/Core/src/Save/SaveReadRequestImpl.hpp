#pragma once
#include <Save/SaveReadRequest.hpp>
#include <FileBatchData.hpp>
#include <condition_variable>
#include <exception>
#include <mutex>

struct SaveReadRequest::Impl {
    struct Work {
        std::mutex mutex;
        std::condition_variable wake;
        bool finished = false;
        std::exception_ptr failure;
        ludork::standard::FileBatchParsedData document;
    };

    std::shared_ptr<Work> work = std::make_shared<Work>();
    ludork::standard::FileBatchDataConversion conversion;
    RuntimeValue result;
    bool complete = false;
};
