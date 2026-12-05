#include <Save/SavePreviewState.hpp>
#include "SaveFileServiceImpl.hpp"

#include <BackgroundTask.hpp>
#include <Runtime/Data.hpp>
#include <Utf8Path.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ludork::engine {

namespace {

std::string cacheKey(const std::string& path) {
    return ludork::standard::pathToGenericUtf8(
        std::filesystem::absolute(ludork::standard::pathFromUtf8(path))
            .lexically_normal());
}

std::shared_ptr<sf::Image> readImage(const RuntimeData& data,
                                     unsigned int width, unsigned int height) {
    const auto* object = data.getIf<RuntimeData::Map>();
    if (object == nullptr) {
        throw std::runtime_error("Save root must be an object");
    }
    const auto found = object->find("screenshot");
    if (found == object->end() || found->second.isNil()) {
        return {};
    }
    const auto* screenshot = found->second.getIf<RuntimeData::Array>();
    if (screenshot == nullptr) {
        throw std::runtime_error("Save screenshot must be a byte array");
    }
    if (screenshot->empty()) {
        return {};
    }
    std::vector<std::uint8_t> bytes;
    bytes.reserve(screenshot->size());
    for (const auto& item : *screenshot) {
        const auto* byte = item.getIf<std::int64_t>();
        if (byte == nullptr || *byte < 0 || *byte > 255) {
            throw std::runtime_error("Invalid save screenshot byte");
        }
        bytes.push_back(static_cast<std::uint8_t>(*byte));
    }
    sf::Image source;
    if (!source.loadFromMemory(bytes.data(), bytes.size())) {
        throw std::runtime_error("Unable to decode save screenshot");
    }
    const auto size = source.getSize();
    if (size.x == 0 || size.y == 0) {
        throw std::runtime_error("Invalid save screenshot dimensions");
    }
    const double scale = std::min({1.0, static_cast<double>(width) / size.x,
                                   static_cast<double>(height) / size.y});
    const sf::Vector2u targetSize{
        std::max(1u, static_cast<unsigned int>(size.x * scale)),
        std::max(1u, static_cast<unsigned int>(size.y * scale))};
    auto target = std::make_shared<sf::Image>(targetSize);
    for (unsigned int y = 0; y < targetSize.y; ++y) {
        for (unsigned int x = 0; x < targetSize.x; ++x) {
            target->setPixel(
                {x, y},
                source.getPixel(
                    {static_cast<unsigned int>(static_cast<std::uint64_t>(x) *
                                               size.x / targetSize.x),
                     static_cast<unsigned int>(static_cast<std::uint64_t>(y) *
                                               size.y / targetSize.y)}));
        }
    }
    return target;
}

}  // namespace

SaveFileServiceImpl::SaveFileServiceImpl() = default;

SaveFileServiceImpl::~SaveFileServiceImpl() {
    shutdown();
}

void SaveFileServiceImpl::initialize() {
    std::lock_guard lifecycleLock(lifecycleMutex_);
    std::lock_guard lock(mutex_);
    stopping_ = false;
}

void SaveFileServiceImpl::shutdown() {
    std::lock_guard lifecycleLock(lifecycleMutex_);
    std::deque<Work> cancelled;
    {
        std::lock_guard lock(mutex_);
        if (stopping_) {
            return;
        }
        stopping_ = true;
        cancelled.swap(previews_.work);
    }
    previews_.ready.notify_all();
    ordered_.ready.notify_all();
    if (!cancelled.empty()) {
        const auto failure = std::make_exception_ptr(
            std::runtime_error("Save preview service is shutting down"));
        for (auto& work : cancelled) {
            if (work.failed) {
                fail(work, failure);
            }
        }
    }
    previews_.worker.join();
    ordered_.worker.join();
    std::lock_guard lock(mutex_);
    cache_.clear();
    revisions_.clear();
}

void SaveFileServiceImpl::enqueuePreview(std::function<void()> work,
                                         Failure failed) {
    enqueue(previews_, {std::move(work), std::move(failed)});
}

void SaveFileServiceImpl::enqueueOrdered(std::function<void()> work,
                                         Failure failed) {
    enqueue(ordered_, {std::move(work), std::move(failed)});
}

void SaveFileServiceImpl::enqueue(Queue& queue, Work work) {
    {
        std::lock_guard lock(mutex_);
        if (stopping_) {
            throw std::runtime_error("Save file service is shutting down");
        }
        if (!queue.worker.joinable()) {
            queue.worker = ludork::standard::BackgroundTask([this, &queue] {
                run(queue);
            });
        }
        work.after = submitted_;
        queue.work.push_back(std::move(work));
        if (&queue == &ordered_) {
            ++submitted_;
        }
    }
    queue.ready.notify_one();
}

void SaveFileServiceImpl::runOrderedAndWait(std::function<void()> work) {
    std::mutex mutex;
    ludork::standard::BackgroundTask::Condition completed;
    bool done = false;
    std::exception_ptr failure;
    const auto finish = [&](std::exception_ptr error) {
        std::lock_guard lock(mutex);
        failure = error;
        done = true;
        completed.notify_one();
    };
    enqueueOrdered(
        [&] {
            work();
            finish(nullptr);
        },
        finish);
    std::unique_lock lock(mutex);
    ludork::standard::BackgroundTask::wait(completed, lock, [&] {
        return done;
    });
    if (failure) {
        std::rethrow_exception(failure);
    }
}

void SaveFileServiceImpl::fail(Work& work, std::exception_ptr error) noexcept {
    try {
        if (work.failed) {
            work.failed(error);
        } else {
            std::rethrow_exception(error);
        }
    } catch (const std::exception& failure) {
        std::cerr << "Save file service: " << failure.what() << '\n';
    } catch (...) {
        std::cerr << "Save file service: unknown error\n";
    }
}

void SaveFileServiceImpl::run(Queue& queue) {
    while (true) {
        Work work;
        {
            std::unique_lock lock(mutex_);
            ludork::standard::BackgroundTask::wait(queue.ready, lock, [&] {
                return stopping_ || (!queue.work.empty() &&
                                     queue.work.front().after <= finished_);
            });
            if (queue.work.empty()) {
                return;
            }
            work = std::move(queue.work.front());
            queue.work.pop_front();
        }
        try {
            work.execute();
        } catch (...) {
            fail(work, std::current_exception());
        }
        if (&queue == &ordered_) {
            bool previewReady;
            {
                std::lock_guard lock(mutex_);
                ++finished_;
                previewReady = !previews_.work.empty() &&
                               previews_.work.front().after <= finished_;
            }
            if (previewReady) {
                previews_.ready.notify_one();
            }
        }
        ludork::standard::BackgroundTask::yield();
    }
}

SaveFileServiceImpl::Preview SaveFileServiceImpl::read(const std::string& path,
                                                       unsigned int width,
                                                       unsigned int height) {
    Preview preview;
    try {
        const auto file = ludork::standard::pathFromUtf8(path);
        if (!std::filesystem::exists(file)) {
            preview.state = SavePreviewState::EMPTY;
            return preview;
        }
        if (!std::filesystem::is_regular_file(file)) {
            throw std::runtime_error("Save path is not a file");
        }
        const auto modified = std::filesystem::last_write_time(file);
        const auto size = std::filesystem::file_size(file);
        const auto key = cacheKey(path);
        std::uint64_t revision;
        {
            std::lock_guard lock(mutex_);
            revision = revisions_[key];
            const auto found = std::find_if(
                cache_.begin(), cache_.end(), [&](const CacheEntry& entry) {
                    return entry.path == key && entry.modified == modified &&
                           entry.size == size && entry.width == width &&
                           entry.height == height;
                });
            if (found != cache_.end()) {
                preview = found->preview;
                cache_.splice(cache_.begin(), cache_, found);
                return preview;
            }
        }
        preview.image =
            readImage(ludork::runtime::loadExactData(file), width, height);
        if (std::filesystem::last_write_time(file) != modified ||
            std::filesystem::file_size(file) != size) {
            throw std::runtime_error(
                "Save changed while reading; retrying on next refresh");
        }
        const auto systemTime =
            std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                modified - std::filesystem::file_time_type::clock::now() +
                std::chrono::system_clock::now());
        preview.modificationTime =
            std::chrono::duration<double>(systemTime.time_since_epoch())
                .count();
        preview.state = SavePreviewState::READY;
        {
            std::lock_guard lock(mutex_);
            if (revisions_[key] == revision) {
                cache_.remove_if([&](const CacheEntry& entry) {
                    return entry.path == key;
                });
                cache_.push_front(
                    {key, modified, size, width, height, preview});
                while (cache_.size() > CacheCapacity) {
                    cache_.pop_back();
                }
            } else {
                preview = {};
                preview.state = SavePreviewState::FAILED;
                preview.error =
                    "Save changed while reading; retrying on next refresh";
            }
        }
    } catch (const std::exception& error) {
        preview.image.reset();
        preview.state = SavePreviewState::FAILED;
        preview.error = error.what();
    }
    return preview;
}

void SaveFileServiceImpl::invalidate(const std::string& path) {
    const auto key = cacheKey(path);
    std::lock_guard lock(mutex_);
    ++revisions_[key];
    cache_.remove_if([&](const CacheEntry& entry) {
        return entry.path == key;
    });
}

SaveFileServiceImpl& saveFileService() {
    static SaveFileServiceImpl service;
    return service;
}

}  // namespace ludork::engine
