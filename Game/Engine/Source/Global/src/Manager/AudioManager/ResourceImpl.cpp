#include "ResourceImpl.hpp"

#include <Runtime/AssetInputStream.hpp>
#include <Runtime/AssetStore.hpp>

#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace ludork::global::audio_manager_impl {

ResourceImpl::PlaybackLease::PlaybackLease(std::shared_ptr<DecodedSound> sound)
    : source(std::move(sound)) {
    // SFML mutates a buffer's attached-sound set on construction and
    // destruction.
    if (source->inPlayback.exchange(true, std::memory_order_acq_rel)) {
        overlap.emplace(source->buffer);
    }
}

ResourceImpl::PlaybackLease::~PlaybackLease() {
    if (!overlap) {
        source->inPlayback.store(false, std::memory_order_release);
    }
}

std::shared_ptr<ResourceImpl::DecodedSound> ResourceImpl::load(
    const std::string& filePath) {
    {
        const std::lock_guard lock(mutex_);
        const auto found = index_.find(filePath);
        if (found != index_.end()) {
            recent_.splice(recent_.begin(), recent_, found->second);
            return found->second->sound;
        }
    }
    std::shared_ptr<DecodedSound> sound = decoded_.getOrLoad(filePath, [&] {
        auto result = std::make_shared<DecodedSound>();
        const auto stream = ludork::runtime::assetStore().open(filePath);
        if (!result->buffer.loadFromStream(*stream)) {
            throw std::runtime_error("Failed to load sound buffer from file: " +
                                     filePath);
        }
        return result;
    });
    const std::uint64_t sampleCount = sound->buffer.getSampleCount();
    if (sampleCount > ByteLimit / sizeof(std::int16_t)) {
        return sound;
    }
    const auto bytes =
        static_cast<std::size_t>(sampleCount) * sizeof(std::int16_t);
    std::list<Entry> nodes;
    nodes.emplace_back(filePath, sound, bytes);
    {
        const std::lock_guard lock(mutex_);
        const auto [entry, inserted] =
            index_.try_emplace(filePath, nodes.begin());
        if (inserted) {
            recent_.splice(recent_.begin(), nodes);
            bytes_ += bytes;
            while (bytes_ > ByteLimit) {
                const auto oldest = std::prev(recent_.end());
                bytes_ -= oldest->bytes;
                index_.erase(oldest->key);
                nodes.splice(nodes.end(), recent_, oldest);
            }
        } else {
            recent_.splice(recent_.begin(), recent_, entry->second);
        }
    }
    return sound;
}

std::shared_ptr<sf::SoundBuffer> ResourceImpl::loadWritable(
    const std::string& filePath) {
    return std::make_shared<sf::SoundBuffer>(load(filePath)->buffer);
}

std::shared_ptr<const sf::SoundBuffer> ResourceImpl::acquirePlayback(
    const std::string& filePath) {
    auto lease = std::make_shared<PlaybackLease>(load(filePath));
    const sf::SoundBuffer* buffer =
        lease->overlap ? &*lease->overlap : &lease->source->buffer;
    return {std::move(lease), buffer};
}

std::size_t ResourceImpl::getMemory() const {
    const std::lock_guard lock(mutex_);
    return bytes_ + recent_.size() * (sizeof(Entry) + sizeof(DecodedSound));
}

}  // namespace ludork::global::audio_manager_impl
