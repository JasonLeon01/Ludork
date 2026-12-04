#pragma once

#include <Runtime/ConcurrentResourceCache.hpp>
#include <Manager/SoundLoadRequest.hpp>

#include <SFML/Audio/SoundBuffer.hpp>

#include <atomic>
#include <cstddef>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace ludork::global::audio_manager_impl {

class ResourceImpl : public std::enable_shared_from_this<ResourceImpl> {
public:
    std::shared_ptr<SoundLoadRequest> request(const std::string& filePath);
    void finishRequests() noexcept;
    std::shared_ptr<sf::SoundBuffer> loadWritable(const std::string& filePath);
    std::shared_ptr<const sf::SoundBuffer> acquirePlayback(
        const std::string& filePath);
    std::size_t getMemory() const;

private:
    struct DecodedSound {
        sf::SoundBuffer buffer;
        std::atomic_bool inPlayback = false;
    };

    struct PlaybackLease {
        PlaybackLease(std::shared_ptr<ResourceImpl> owner,
                      const std::string& filePath,
                      std::shared_ptr<DecodedSound> source);
        ~PlaybackLease();
        PlaybackLease(const PlaybackLease&) = delete;
        PlaybackLease& operator=(const PlaybackLease&) = delete;

        std::shared_ptr<DecodedSound> source;
        std::weak_ptr<ResourceImpl> owner;
        std::string key;
        std::list<sf::SoundBuffer> overlap;
    };

    struct Entry {
        std::string key;
        std::shared_ptr<DecodedSound> sound;
        std::size_t bytes;
        std::list<sf::SoundBuffer> idle;
    };

    std::shared_ptr<DecodedSound> load(const std::string& filePath);

    static constexpr std::size_t ByteLimit = 8 * 1024 * 1024;
    ludork::runtime::ConcurrentResourceCache<DecodedSound> decoded_;
    mutable std::mutex mutex_;
    std::list<Entry> recent_;
    std::unordered_map<std::string, std::list<Entry>::iterator> index_;
    std::size_t bytes_ = 0;
    std::optional<ludork::standard::BatchWorkerPool> workers_;
    std::unordered_map<std::string, std::weak_ptr<SoundLoadRequest>> requests_;
};

}  // namespace ludork::global::audio_manager_impl
