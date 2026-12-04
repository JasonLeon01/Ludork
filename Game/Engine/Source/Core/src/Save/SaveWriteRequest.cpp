#include <Save/SaveWriteRequest.hpp>

#include "SaveFileServiceImpl.hpp"
#include "SaveWriteRequestImpl.hpp"
#include "SaveSlotScan.hpp"
#include <BackgroundTask.hpp>
#include <Runtime/Data.hpp>
#include <Utf8Path.hpp>

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <utility>

void saveRuntimeData(const std::string& path, const RuntimeData& value) {
    auto& service = ludork::engine::saveFileService();
    service.runOrderedAndWait([&] {
        saveData(path, value);
        service.invalidate(path);
    });
}

SaveWriteRequest::SaveWriteRequest() : impl_(std::make_unique<Impl>()) {}
SaveWriteRequest::~SaveWriteRequest() = default;

std::shared_ptr<SaveWriteRequest> SaveWriteRequest::begin(
    const std::string& path, RuntimeData data, std::optional<sf::Image> image) {
    if (!data.getIf<RuntimeData::Map>()) {
        throw std::invalid_argument("Save root must be an object");
    }
    return submit(path, std::move(data), std::move(image), true);
}

std::shared_ptr<SaveWriteRequest> SaveWriteRequest::beginAuto(
    const std::string& prefix, const std::string& extension, int count,
    RuntimeData data, std::optional<sf::Image> image) {
    if (count <= 0 || !data.getIf<RuntimeData::Map>()) {
        throw std::invalid_argument(
            "Automatic saves require a positive slot count and an object");
    }
    return submit(prefix, std::move(data), std::move(image), true, extension,
                  count);
}

int SaveWriteRequest::getSlot() const {
    getResult();
    return impl_->slot;
}

void SaveWriteRequest::write(const std::string& path, RuntimeData data) {
    submit(path, std::move(data), std::nullopt, false)->wait();
}

std::shared_ptr<SaveWriteRequest> SaveWriteRequest::submit(
    const std::string& path, RuntimeData data, std::optional<sf::Image> image,
    bool replaceScreenshot, const std::string& extension, int count) {
    auto request = std::shared_ptr<SaveWriteRequest>(new SaveWriteRequest());
    const auto destination =
        std::filesystem::absolute(ludork::standard::pathFromUtf8(path));
    auto& service = ludork::engine::saveFileService();
    const auto finish = [request](std::exception_ptr failure) {
        auto& impl = *request->impl_;
        {
            std::lock_guard lock(impl.mutex);
            impl.failure = failure;
            impl.finished = true;
        }
        impl.completed.notify_all();
    };
    service.enqueueOrdered(
        [request, destination,
         pathText = ludork::standard::pathToUtf8(destination),
         data = std::move(data), image = std::move(image), replaceScreenshot,
         extension, count, finish, &service]() mutable {
            auto& impl = *request->impl_;
            auto target = destination;
            if (count > 0) {
                const auto pathAt = [&](int slot) {
                    return pathText + std::to_string(slot) + extension;
                };
                impl.slot =
                    ludork::engine::SaveSlotScan::run(count, pathAt).nextSlot();
                pathText = pathAt(impl.slot);
                target = ludork::standard::pathFromUtf8(pathText);
            }
            if (replaceScreenshot) {
                auto& object = *data.getMutableIf<RuntimeData::Map>();
                if (image) {
                    impl.screenshot = image->saveToMemory("png");
                    if (!impl.screenshot) {
                        throw std::runtime_error(
                            "Failed to encode save screenshot as PNG");
                    }
                    RuntimeData::Array bytes;
                    bytes.reserve(impl.screenshot->size());
                    for (auto byte : *impl.screenshot) {
                        bytes.emplace_back(static_cast<std::int64_t>(byte));
                    }
                    object.insert_or_assign("screenshot",
                                            RuntimeData(std::move(bytes)));
                } else {
                    object.erase("screenshot");
                }
                ludork::standard::BackgroundTask::yield();
            }
            ludork::runtime::writeSaveFile(target, data);
            service.invalidate(pathText);
            finish(nullptr);
        },
        [finish, path](std::exception_ptr failure) {
            finish(failure);
            try {
                std::rethrow_exception(failure);
            } catch (const std::exception& error) {
                std::cerr << "Failed to save " << path << ": " << error.what()
                          << '\n';
            } catch (...) {
                std::cerr << "Failed to save " << path << ": unknown error\n";
            }
        });
    return request;
}

std::string SaveWriteRequest::getStatus() const {
    std::lock_guard lock(impl_->mutex);
    if (!impl_->finished) {
        return "pending";
    }
    return impl_->failure ? "failed" : "ready";
}

void SaveWriteRequest::getResult() const {
    std::lock_guard lock(impl_->mutex);
    if (!impl_->finished) {
        throw std::logic_error("Save write is pending");
    }
    if (impl_->failure) {
        std::rethrow_exception(impl_->failure);
    }
}

void SaveWriteRequest::wait() const {
    std::unique_lock lock(impl_->mutex);
    ludork::standard::BackgroundTask::wait(impl_->completed, lock, [this] {
        return impl_->finished;
    });
    if (impl_->failure) {
        std::rethrow_exception(impl_->failure);
    }
}

std::optional<std::vector<std::uint8_t>> SaveWriteRequest::getScreenshot()
    const {
    wait();
    return impl_->screenshot;
}
