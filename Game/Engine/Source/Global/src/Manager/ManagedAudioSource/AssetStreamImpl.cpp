#include "AssetStreamImpl.hpp"
#include "AudioLifecycle.hpp"
#include <SFML/Audio/Music.hpp>
#include <utility>

namespace ludork::global::managed_audio_source_impl {

thread_local AssetStreamImpl::OpeningScope* AssetStreamImpl::opening_ = nullptr;

AssetStreamImpl::OpeningScope::OpeningScope(AssetStreamImpl& source)
    : lock(audioGraphMutex()),
      stream(source),
      previous(std::exchange(opening_, this)) {}

AssetStreamImpl::OpeningScope::~OpeningScope() {
    opening_ = previous;
}

AssetStreamImpl::AssetStreamImpl(std::unique_ptr<sf::InputStream> stream)
    : stream_(std::move(stream)) {}

bool AssetStreamImpl::open(sf::Music& music) {
    const OpeningScope scope(*this);
    return music.openFromStream(*this);
}

std::optional<std::size_t> AssetStreamImpl::read(void* data, std::size_t size) {
    return access<&sf::InputStream::read>(data, size);
}
std::optional<std::size_t> AssetStreamImpl::seek(std::size_t position) {
    return access<&sf::InputStream::seek>(position);
}
std::optional<std::size_t> AssetStreamImpl::tell() {
    return access<&sf::InputStream::tell>();
}
std::optional<std::size_t> AssetStreamImpl::getSize() {
    return access<&sf::InputStream::getSize>();
}

}  // namespace ludork::global::managed_audio_source_impl
