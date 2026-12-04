#include "ResourceImpl.hpp"

#include <Runtime/AssetInputStream.hpp>
#include <Runtime/AssetStore.hpp>

#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace ludork::global::audio_manager_impl {

ResourceImpl::PlaybackLease::PlaybackLease(std::shared_ptr<ResourceImpl> cache,
                                           const std::string& filePath,
                                           std::shared_ptr<DecodedSound> sound)
    : source(std::move(sound)) {
    if (!source->inPlayback.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    // SFML mutates attached-sound sets even when the PCM is read-only.
    owner = cache;
    key = filePath;
    {
        const std::lock_guard lock(cache->mutex_);
        const auto found = cache->index_.find(key);
        if (found != cache->index_.end()) {
            auto& entry = *found->second;
            if (!entry.idle.empty()) {
                overlap.splice(overlap.begin(), entry.idle, entry.idle.begin());
                cache->bytes_ -= entry.bytes;
                return;
            }
        }
    }
    overlap.emplace_back(source->buffer);
}

ResourceImpl::PlaybackLease::~PlaybackLease() {
    if (overlap.empty()) {
        source->inPlayback.store(false, std::memory_order_release);
        return;
    }
    if (auto cache = owner.lock()) {
        const std::lock_guard lock(cache->mutex_);
        const auto found = cache->index_.find(key);
        if (found != cache->index_.end()) {
            auto& entry = *found->second;
            if (entry.sound == source &&
                entry.bytes <= ByteLimit - cache->bytes_) {
                entry.idle.splice(entry.idle.begin(), overlap);
                cache->bytes_ += entry.bytes;
            }
        }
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
    nodes.push_back({filePath, sound, bytes, {}});
    {
        const std::lock_guard lock(mutex_);
        const auto [entry, inserted] =
            index_.try_emplace(filePath, nodes.begin());
        if (inserted) {
            recent_.splice(recent_.begin(), nodes);
            bytes_ += bytes;
            while (bytes_ > ByteLimit) {
                const auto oldest = std::prev(recent_.end());
                bytes_ -= oldest->bytes * (oldest->idle.size() + 1);
                index_.erase(oldest->key);
                nodes.splice(nodes.end(), recent_, oldest);
            }
        } else {
            recent_.splice(recent_.begin(), recent_, entry->second);
        }
    }
    return sound;
}

std::shared_ptr<SoundLoadRequest> ResourceImpl::request(
    const std::string& filePath) {
    const auto pending = requests_.find(filePath);
    if (pending != requests_.end()) {
        if (auto request = pending->second.lock()) {
            if (!request->task_->ready() || request->buffer_) {
                return request;
            }
        }
    }
    auto request = std::shared_ptr<SoundLoadRequest>(new SoundLoadRequest());
    {
        const std::lock_guard lock(mutex_);
        const auto found = index_.find(filePath);
        if (found != index_.end()) {
            recent_.splice(recent_.begin(), recent_, found->second);
            const auto& sound = found->second->sound;
            request->buffer_ = {sound, &sound->buffer};
            return request;
        }
    }
    std::erase_if(requests_, [](const auto& entry) {
        return entry.second.expired();
    });
    if (!workers_) {
        workers_.emplace();
    }
    // Install the registry entry before submission so shutdown can drain all
    // accepted work even when the caller immediately releases its handle.
    requests_[filePath] = request;
    request->task_ = workers_->submit(0, [this, filePath, request] {
        auto sound = load(filePath);
        request->buffer_ = {sound, &sound->buffer};
    });
    return request;
}

void ResourceImpl::finishRequests() noexcept {
    for (const auto& [key, weak] : requests_) {
        if (const auto request = weak.lock()) {
            try {
                request->task_->wait();
            } catch (...) {
                // The request retains its exception for observers.
            }
        }
    }
}

std::shared_ptr<sf::SoundBuffer> ResourceImpl::loadWritable(
    const std::string& filePath) {
    return std::make_shared<sf::SoundBuffer>(load(filePath)->buffer);
}

std::shared_ptr<const sf::SoundBuffer> ResourceImpl::acquirePlayback(
    const std::string& filePath) {
    auto lease = std::make_shared<PlaybackLease>(shared_from_this(), filePath,
                                                 load(filePath));
    const sf::SoundBuffer* buffer = lease->overlap.empty()
                                        ? &lease->source->buffer
                                        : &lease->overlap.front();
    return {std::move(lease), buffer};
}

std::size_t ResourceImpl::getMemory() const {
    const std::lock_guard lock(mutex_);
    return bytes_ + recent_.size() * (sizeof(Entry) + sizeof(DecodedSound));
}

}  // namespace ludork::global::audio_manager_impl
