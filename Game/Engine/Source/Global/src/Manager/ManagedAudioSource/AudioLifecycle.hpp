#pragma once

#include "EffectImpl.hpp"

#include <SFML/Audio/SoundSource.hpp>

#include <mutex>

namespace ludork::global::managed_audio_source_impl {

std::mutex& audioGraphMutex();
void requireManagedAudioLifecycleCaller();

template <typename Source>
bool playManagedAudio(Source& source, EffectImpl& effect,
                      std::mutex& mutationMutex, bool firstStart = false) {
    requireManagedAudioLifecycleCaller();
    const std::lock_guard<std::mutex> lock(mutationMutex);
    if (firstStart && effect.wasExplicitlyStopped()) {
        return false;
    }
    effect.preparePlaying();
    source.Source::play();
    effect.markPlaying();
    return true;
}

template <typename Source>
void stopManagedAudio(Source& source, EffectImpl& effect,
                      std::mutex& mutationMutex) {
    RetiredProcessorGenerations reclaimed;
    {
        const std::lock_guard<std::mutex> lock(mutationMutex);
        effect.cancel();
        source.Source::stop();
        effect.clear();
        effect.waitForCallbacks();
        reclaimed = effect.takeAllRetired();
    }
}

void replaceManagedAudioEffect(
    EffectImpl& effect, std::mutex& mutationMutex,
    sf::SoundSource::EffectProcessor effectProcessor);
void abortManagedAudioEffectAttachment(EffectImpl& effect,
                                       std::mutex& mutationMutex);

template <typename Source>
void notifyManagedAudioNaturalInputEnded(Source& source, EffectImpl& effect,
                                         std::mutex& mutationMutex) noexcept {
    const std::lock_guard<std::mutex> lock(mutationMutex);
    if (source.Source::getStatus() == sf::SoundSource::Status::Stopped &&
        !effect.wasExplicitlyStopped()) {
        effect.notifyNaturalInputEnded();
    }
}

}  // namespace ludork::global::managed_audio_source_impl
