#pragma once

#include <SFML/System/InputStream.hpp>
#include <memory>
#include <mutex>

namespace sf {
class Music;
}

namespace ludork::global::managed_audio_source_impl {

class AssetStreamImpl final : public sf::InputStream {
public:
    explicit AssetStreamImpl(std::unique_ptr<sf::InputStream> stream);
    bool open(sf::Music& music);
    std::optional<std::size_t> read(void* data, std::size_t size) override;
    std::optional<std::size_t> seek(std::size_t position) override;
    std::optional<std::size_t> tell() override;
    std::optional<std::size_t> getSize() override;

private:
    struct OpeningScope {
        explicit OpeningScope(AssetStreamImpl& stream);
        ~OpeningScope();
        std::unique_lock<std::mutex> lock;
        AssetStreamImpl& stream;
        OpeningScope* previous;
    };

    template <auto Operation, typename... Args>
    std::optional<std::size_t> access(Args... args) {
        // Mixer reads never acquire or release another thread's graph lock.
        if (!opening_ || &opening_->stream != this) {
            return ((*stream_).*Operation)(args...);
        }
        opening_->lock.unlock();
        std::optional<std::size_t> result;
        try {
            result = ((*stream_).*Operation)(args...);
        } catch (...) {
            opening_->lock.lock();
            throw;
        }
        opening_->lock.lock();
        return result;
    }

    std::unique_ptr<sf::InputStream> stream_;
    static thread_local OpeningScope* opening_;
};

}  // namespace ludork::global::managed_audio_source_impl
