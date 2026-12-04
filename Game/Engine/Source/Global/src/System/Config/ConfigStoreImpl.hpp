#pragma once

#include <ConfigParser.hpp>
#include <BackgroundTask.hpp>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <filesystem>
#include <memory>
#include <string>

namespace ludork::global::system_impl {

class ConfigStoreImpl {
public:
    static void init(
        const std::shared_ptr<ludork::standard::ConfigParser>& data,
        const std::string& dataFilePath);
    static ludork::standard::ConfigParser& data();
    static void setIniData(const std::string& key, const std::string& value);
    static void setIniData(const std::string& key, float value);
    static void setIniData(const std::string& key, int value);
    static void setIniData(const std::string& key, bool value);
    static void shutdown() noexcept;

private:
    static ConfigStoreImpl& instance();
    ~ConfigStoreImpl();
    void startWriter();
    void finishWriter();
    void writePending();

    std::shared_ptr<ludork::standard::ConfigParser> data_;
    std::filesystem::path dataFilePath_;
    std::mutex lifecycleMutex_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::chrono::steady_clock::time_point deadline_;
    std::shared_ptr<const ludork::standard::ConfigParser> snapshot_;
    bool pending_ = false;
    std::exception_ptr failure_;
    bool stopping_ = false;
    ludork::standard::BackgroundTask writer_;
};

}  // namespace ludork::global::system_impl
