#pragma once

#include <BatchWorkerPool.hpp>
#include <CoreMinimal.hpp>
#include <GlobalRuntimeApi.hpp>

namespace sf {
class SoundBuffer;
}

namespace ludork::global::audio_manager_impl {
class ResourceImpl;
}

BIND_CLASS(metadata = false)
class LUDORK_GLOBAL_API SoundLoadRequest {
public:
    SoundLoadRequest(const SoundLoadRequest&) = delete;
    SoundLoadRequest& operator=(const SoundLoadRequest&) = delete;

    /// Return false while decoding, true when ready, or rethrow the load error.
    BIND_METHOD(metadata = false)
    bool isReady() const;

private:
    friend class ludork::global::audio_manager_impl::ResourceImpl;
    SoundLoadRequest() = default;
    std::shared_ptr<ludork::standard::BatchWorkerPool::Task> task_;
    std::shared_ptr<const sf::SoundBuffer> buffer_;
};
