#pragma once

#ifndef __EMSCRIPTEN__
#include <BatchWorkerPool.hpp>
#endif

#include <array>
#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace sf {
class Image;
}

namespace ludork::engine {

class AnimationFrame;

class AnimationFrameCache {
public:
    static AnimationFrameCache& instance();
    ~AnimationFrameCache();
    std::shared_ptr<AnimationFrame> request(const std::string& encoded,
                                            bool base64, bool prefetch);
    std::shared_ptr<const sf::Image> resolve(
        const std::shared_ptr<AnimationFrame>& frame);
    void clear() noexcept;

private:
    static constexpr std::size_t ByteLimit = 16 * 1024 * 1024;
    std::array<std::mutex, 32> lookupMutexes_;
    std::mutex mutex_;
    std::uint64_t generation_ = 0;
    std::unordered_multimap<std::size_t, std::weak_ptr<AnimationFrame>>
        entries_;
    std::size_t insertsSinceSweep_ = 0;
    std::list<std::shared_ptr<AnimationFrame>> recent_;
    std::size_t retainedBytes_ = 0;
#ifndef __EMSCRIPTEN__
    std::unique_ptr<ludork::standard::BatchWorkerPool> workers_;
    std::vector<std::shared_ptr<ludork::standard::BatchWorkerPool::Task>>
        tasks_;
#endif
};

}  // namespace ludork::engine
