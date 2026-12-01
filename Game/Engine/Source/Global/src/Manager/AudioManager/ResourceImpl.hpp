#pragma once

#include <Runtime/ConcurrentResourceCache.hpp>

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

class ResourceImpl {
public:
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
        explicit PlaybackLease(std::shared_ptr<DecodedSound> source);
        ~PlaybackLease();
        PlaybackLease(const PlaybackLease&) = delete;
        PlaybackLease& operator=(const PlaybackLease&) = delete;

        std::shared_ptr<DecodedSound> source;
        std::optional<sf::SoundBuffer> overlap;
    };

    struct Entry {
        std::string key;
        std::shared_ptr<DecodedSound> sound;
        std::size_t bytes;
    };

    std::shared_ptr<DecodedSound> load(const std::string& filePath);

    static constexpr std::size_t ByteLimit = 8 * 1024 * 1024;
    ludork::runtime::ConcurrentResourceCache<DecodedSound> decoded_;
    mutable std::mutex mutex_;
    std::list<Entry> recent_;
    std::unordered_map<std::string, std::list<Entry>::iterator> index_;
    std::size_t bytes_ = 0;
};

}  // namespace ludork::global::audio_manager_impl
