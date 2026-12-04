#include "ConfigStoreImpl.hpp"

#include <Utf8Path.hpp>
#include <DataFile.hpp>
#include <iostream>
#include <utility>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace ludork::global::system_impl {

ConfigStoreImpl& ConfigStoreImpl::instance() {
    static ConfigStoreImpl store;
    return store;
}

ConfigStoreImpl::~ConfigStoreImpl() {
    if (writer_.joinable()) {
        finishWriter();
    }
}

void ConfigStoreImpl::init(
    const std::shared_ptr<ludork::standard::ConfigParser>& data,
    const std::string& dataFilePath) {
    if (!data) {
        throw std::invalid_argument("System config data cannot be nil");
    }
    auto& store = instance();
    const std::lock_guard lifecycleLock(store.lifecycleMutex_);
    store.finishWriter();
    if (store.failure_) {
        std::rethrow_exception(store.failure_);
    }
    store.snapshot_.reset();
    store.data_ = data;
    store.dataFilePath_ = ludork::standard::pathFromUtf8(dataFilePath);
    if (!data->hasSection("Main")) {
        data->addSection("Main");
    }
}

ludork::standard::ConfigParser& ConfigStoreImpl::data() {
    return *instance().data_;
}

void ConfigStoreImpl::setIniData(const std::string& key,
                                 const std::string& value) {
    auto& store = instance();
    const std::lock_guard lifecycleLock(store.lifecycleMutex_);
    const std::lock_guard lock(store.mutex_);
    if (!store.data_) {
        return;
    }
    store.data_->set("Main", key, value);
    if (store.snapshot_ && !store.failure_ &&
        *store.snapshot_ == *store.data_) {
        return;
    }
    store.snapshot_ =
        std::make_shared<const ludork::standard::ConfigParser>(*store.data_);
    store.pending_ = true;
    store.deadline_ =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
    store.failure_ = {};
    store.startWriter();
    store.wake_.notify_one();
}

void ConfigStoreImpl::startWriter() {
    if (!writer_.joinable()) {
        writer_ = ludork::standard::BackgroundTask([this] {
            writePending();
        });
    }
}

void ConfigStoreImpl::finishWriter() {
    {
        const std::lock_guard lock(mutex_);
        if (pending_) {
            startWriter();
        }
        if (!writer_.joinable()) {
            return;
        }
        stopping_ = true;
    }
    wake_.notify_one();
    writer_.join();
    stopping_ = false;
}

void ConfigStoreImpl::writePending() {
    std::unique_lock lock(mutex_);
    while (true) {
        ludork::standard::BackgroundTask::wait(wake_, lock, [this] {
            return stopping_ || (pending_ && !failure_);
        });
        if (!pending_) {
            return;
        }
        if (!stopping_ && std::chrono::steady_clock::now() < deadline_) {
#ifdef __EMSCRIPTEN__
            lock.unlock();
            ludork::standard::BackgroundTask::yield();
            lock.lock();
#else
            const auto deadline = deadline_;
            wake_.wait_until(lock, deadline);
#endif
            continue;
        }
        const auto snapshot = snapshot_;
        pending_ = false;
        const bool finalAttempt = stopping_;
        lock.unlock();
        std::exception_ptr failure;
        try {
            ludork::standard::replacePersistentFileBytes(
                dataFilePath_, snapshot->serialize(dataFilePath_));
        } catch (const std::exception& error) {
            failure = std::current_exception();
            std::cerr << "Failed to save configuration "
                      << ludork::standard::pathToUtf8(dataFilePath_) << ": "
                      << error.what() << '\n';
        }
        lock.lock();
        if (!pending_) {
            failure_ = failure;
            if (failure) {
                pending_ = true;
                if (finalAttempt) {
                    return;
                }
            }
        }
    }
}

void ConfigStoreImpl::setIniData(const std::string& key, float value) {
    std::ostringstream stream;
    stream << std::setprecision(8) << value;
    setIniData(key, stream.str());
}

void ConfigStoreImpl::setIniData(const std::string& key, int value) {
    setIniData(key, std::to_string(value));
}

void ConfigStoreImpl::setIniData(const std::string& key, bool value) {
    setIniData(key, std::string(value ? "true" : "false"));
}

void ConfigStoreImpl::shutdown() noexcept {
    auto& store = instance();
    const std::lock_guard lifecycleLock(store.lifecycleMutex_);
    store.finishWriter();
    store.data_.reset();
    if (!store.failure_) {
        store.dataFilePath_.clear();
        store.snapshot_.reset();
    }
}

}  // namespace ludork::global::system_impl
