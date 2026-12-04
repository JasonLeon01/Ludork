#pragma once

#ifdef __EMSCRIPTEN__
#include <BackgroundTask.hpp>
#include <chrono>
#endif
#include <cstddef>
#include <cstdint>
#include <exception>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>

namespace ludork::runtime {

template <typename Resource, bool RetainStrong = false>
class ConcurrentResourceCache {
public:
    template <typename Loader>
    std::shared_ptr<Resource> getOrLoad(const std::string& key,
                                        Loader&& loader) {
        std::shared_ptr<LoadState> pending;
        {
            std::shared_lock lock(mutex_);
            if (const Entry* entry = findLocked(key)) {
                if (std::shared_ptr<Resource> resource =
                        retainedResource(*entry)) {
                    return resource;
                }
                pending = entry->pending;
            }
        }
        if (pending != nullptr) {
            return waitForLoad(*pending);
        }

        std::uint64_t generation = 0;
        bool ownsLoad = false;
        {
            std::unique_lock lock(mutex_);
            if (!entries_) {
                entries_ = std::make_unique<Entries>();
            }
            Entry& entry = (*entries_)[key];
            if (std::shared_ptr<Resource> resource = retainedResource(entry)) {
                return resource;
            }
            if (entry.pending != nullptr) {
                pending = entry.pending;
            } else {
                pending = std::make_shared<LoadState>();
                entry.pending = pending;
                generation = generation_;
                ownsLoad = true;
            }
        }
        if (!ownsLoad) {
            return waitForLoad(*pending);
        }

        std::shared_ptr<Resource> loaded;
        try {
            loaded = std::forward<Loader>(loader)();
        } catch (...) {
            const std::exception_ptr failure = std::current_exception();
            finishFailedLoad(key, generation, pending);
            pending->promise.set_exception(failure);
            std::rethrow_exception(failure);
        }

        {
            std::unique_lock lock(mutex_);
            Entry* entry = findLocked(key);
            if (generation_ == generation && entry &&
                entry->pending == pending) {
                entry->weak = loaded;
                if constexpr (RetainStrong) {
                    entry->strong = loaded;
                }
                entry->pending.reset();
                ++coldPublications_;
                if constexpr (!RetainStrong) {
                    if (coldPublications_ >= SweepInterval) {
                        removeExpiredLocked();
                        coldPublications_ = 0;
                    }
                }
            }
        }
        pending->promise.set_value(loaded);
        return loaded;
    }

    std::size_t entryCount() {
        std::unique_lock lock(mutex_);
        if (!entries_) {
            return 0;
        }
        if constexpr (!RetainStrong) {
            removeExpiredLocked();
            coldPublications_ = 0;
        }
        return entries_->size();
    }

    std::optional<std::string> findKey(
        const std::shared_ptr<Resource>& resource) {
        if (resource == nullptr) {
            return std::nullopt;
        }
        const std::shared_lock lock(mutex_);
        if (!entries_) {
            return std::nullopt;
        }
        for (const auto& [key, entry] : *entries_) {
            if (retainedResource(entry) == resource) {
                return key;
            }
        }
        return std::nullopt;
    }

    void clear() noexcept {
        decltype(entries_) retired;
        {
            std::unique_lock lock(mutex_);
            ++generation_;
            entries_.swap(retired);
            coldPublications_ = 0;
        }
    }

private:
    struct LoadState {
        std::promise<std::shared_ptr<Resource>> promise;
        std::shared_future<std::shared_ptr<Resource>> future =
            promise.get_future().share();
#ifdef __EMSCRIPTEN__
        const void* owner = ludork::standard::BackgroundTask::currentFiber();
#else
        std::thread::id owner = std::this_thread::get_id();
#endif
    };

    struct Entry {
        std::weak_ptr<Resource> weak;
        std::shared_ptr<Resource> strong;
        std::shared_ptr<LoadState> pending;
    };

    using Entries = std::unordered_map<std::string, Entry>;
    static constexpr std::size_t SweepInterval = 64;

    Entry* findLocked(const std::string& key) {
        if (!entries_) {
            return nullptr;
        }
        const auto found = entries_->find(key);
        return found == entries_->end() ? nullptr : &found->second;
    }

    static std::shared_ptr<Resource> retainedResource(const Entry& entry) {
        if constexpr (RetainStrong) {
            return entry.strong;
        }
        return entry.weak.lock();
    }

    static std::shared_ptr<Resource> waitForLoad(LoadState& pending) {
#ifdef __EMSCRIPTEN__
        using ludork::standard::BackgroundTask;
        if (pending.owner == BackgroundTask::currentFiber()) {
            throw std::logic_error("Recursive load of the same resource");
        }
        while (pending.future.wait_for(std::chrono::seconds(0)) !=
               std::future_status::ready) {
            BackgroundTask::poll();
            BackgroundTask::yield();
        }
#else
        if (pending.owner == std::this_thread::get_id()) {
            throw std::logic_error("Recursive load of the same resource");
        }
#endif
        return pending.future.get();
    }

    void finishFailedLoad(const std::string& key, std::uint64_t generation,
                          const std::shared_ptr<LoadState>& pending) {
        std::unique_lock lock(mutex_);
        const Entry* entry = findLocked(key);
        if (generation_ == generation && entry && entry->pending == pending) {
            entries_->erase(key);
        }
    }

    void removeExpiredLocked() {
        for (auto iterator = entries_->begin(); iterator != entries_->end();) {
            if (iterator->second.pending == nullptr &&
                iterator->second.weak.expired()) {
                iterator = entries_->erase(iterator);
            } else {
                ++iterator;
            }
        }
    }

    std::shared_mutex mutex_;
    std::unique_ptr<Entries> entries_;
    std::uint64_t generation_ = 0;
    std::size_t coldPublications_ = 0;
};

}  // namespace ludork::runtime
