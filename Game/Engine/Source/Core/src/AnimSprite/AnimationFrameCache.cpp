#include "AnimationFrameCache.hpp"
#include "AnimationFrame.hpp"

#include <algorithm>
#include <functional>
#include <system_error>
#include <utility>

namespace ludork::engine {

AnimationFrameCache& AnimationFrameCache::instance() {
    static AnimationFrameCache cache;
    return cache;
}

AnimationFrameCache::~AnimationFrameCache() {
    clear();
}

std::shared_ptr<AnimationFrame> AnimationFrameCache::request(
    const std::string& encoded, bool base64, bool prefetch) {
    const auto hash = std::hash<std::string>{}(encoded);
    // Equal hashes share an insertion lock while comparing immutable frame
    // bytes.
    const std::lock_guard lookupLock(
        lookupMutexes_[hash % lookupMutexes_.size()]);
    std::unique_lock lock(mutex_);
    std::vector<std::shared_ptr<AnimationFrame>> candidates;
    const auto [first, last] = entries_.equal_range(hash);
    for (auto it = first; it != last;) {
        if (auto frame = it->second.lock()) {
            candidates.push_back(std::move(frame));
            ++it;
        } else {
            it = entries_.erase(it);
        }
    }
    const auto generation = generation_;
    lock.unlock();
    for (const auto& candidate : candidates) {
        if (candidate->base64_ == base64 && candidate->encoded_ == encoded) {
            return candidate;
        }
    }
    auto frame = std::make_shared<AnimationFrame>(encoded, base64, generation);
    candidates.clear();
    lock.lock();
    if (generation != generation_) {
        // An overlapping clear invalidated the lookup. Leave this caller's
        // frame uncached.
        return frame;
    }
    if (++insertsSinceSweep_ >= 64) {
        std::erase_if(entries_, [](const auto& entry) {
            return entry.second.expired();
        });
        insertsSinceSweep_ = 0;
    }
    entries_.emplace(hash, frame);
#ifndef __EMSCRIPTEN__
    if (prefetch) {
        if (!workers_) {
            workers_ = std::make_unique<ludork::standard::BatchWorkerPool>();
        }
        std::erase_if(tasks_, [](const auto& task) {
            return task->ready();
        });
        tasks_.reserve(tasks_.size() + 1);
        try {
            tasks_.push_back(workers_->submit(1, [weak = std::weak_ptr(frame)] {
                if (const auto frame = weak.lock()) {
                    frame->prepare();
                }
            }));
        } catch (const std::system_error&) {
            // Demand can still decode this frame when no worker can start.
        }
    }
#else
    static_cast<void>(prefetch);
#endif
    return frame;
}

std::shared_ptr<const sf::Image> AnimationFrameCache::resolve(
    const std::shared_ptr<AnimationFrame>& frame) {
    frame->prepare();
    if (frame->failure_) {
        std::rethrow_exception(frame->failure_);
    }
    if (!frame->image_ || frame->bytes_ > ByteLimit) {
        return frame->image_;
    }
    const std::lock_guard lock(mutex_);
    if (frame->generation_ == generation_) {
        if (frame->retained_) {
            recent_.splice(recent_.begin(), recent_, frame->position_);
        } else {
            while (retainedBytes_ > ByteLimit - frame->bytes_) {
                const auto& oldest = recent_.back();
                retainedBytes_ -= oldest->bytes_;
                oldest->retained_ = false;
                recent_.pop_back();
            }
            recent_.push_front(frame);
            frame->position_ = recent_.begin();
            frame->retained_ = true;
            retainedBytes_ += frame->bytes_;
        }
    }
    return frame->image_;
}

void AnimationFrameCache::clear() noexcept {
#ifndef __EMSCRIPTEN__
    decltype(tasks_) tasks;
    decltype(workers_) workers;
#endif
    {
        const std::lock_guard lock(mutex_);
        ++generation_;
        entries_.clear();
        recent_.clear();
        retainedBytes_ = 0;
        insertsSinceSweep_ = 0;
#ifndef __EMSCRIPTEN__
        tasks.swap(tasks_);
        workers.swap(workers_);
#endif
    }
#ifndef __EMSCRIPTEN__
    for (const auto& task : tasks) {
        task->cancel();
    }
    for (const auto& task : tasks) {
        task->wait();
    }
#endif
}

}  // namespace ludork::engine
