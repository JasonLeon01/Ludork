#include <AudioConfig.hpp>
#include <Manager/AudioManager.hpp>
#include <Filters/MusicFilter.hpp>
#include <Manager/AudioEffectControl.hpp>
#include <Manager/ManagedMusic.hpp>
#include <Manager/ManagedSound.hpp>

#include "AudioManager/AudioImpl.hpp"
#include "AudioManager/EffectAttachmentImpl.hpp"
#include "AudioManager/ResourceImpl.hpp"
#include "AudioManager/ShutdownBarrier.hpp"
#include "AudioManager/SpatialImpl.hpp"

#include <Filters/SoundFilter.hpp>
#include <Manager/TimeManager.hpp>

#include "AudioEffectLuaRuntime.hpp"

#include <Runtime/AssetPath.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {
using ludork::global::audio::AudioEffectAttacher;
using ludork::global::audio::ManagedMusic;
using ludork::global::audio::ManagedSound;
using ludork::global::audio_manager_impl::AudioDeviceLease;
using AudioCreationScope = ludork::global::audio_manager_impl::CreationScope;
using ludork::global::audio_manager_impl::applyAudioFilter;
using ludork::global::audio_manager_impl::applyMusicSettings;
using ludork::global::audio_manager_impl::applySoundSettings;
using ludork::global::audio_manager_impl::attachEffect;
using ludork::global::audio_manager_impl::isSpatial;
using ludork::global::audio_manager_impl::MusicRecord;
using ludork::global::audio_manager_impl::positionOf;
using ludork::global::audio_manager_impl::SoundRecord;
using ludork::global::audio_manager_impl::VoiceRecord;

auto& audioDeviceLease =
    ludork::global::audio_manager_impl::audioImpl().deviceLease;
auto& soundResources =
    ludork::global::audio_manager_impl::audioImpl().resources;
auto& sounds = ludork::global::audio_manager_impl::audioImpl().sounds;
auto& voice = ludork::global::audio_manager_impl::audioImpl().voice;
auto& musics = ludork::global::audio_manager_impl::audioImpl().musics;
auto& soundEffect = ludork::global::audio_manager_impl::audioImpl().soundEffect;
auto& voiceEffect = ludork::global::audio_manager_impl::audioImpl().voiceEffect;
auto& musicEffect = ludork::global::audio_manager_impl::audioImpl().musicEffect;
auto& soundGeneration =
    ludork::global::audio_manager_impl::audioImpl().soundGeneration;
auto& voiceGeneration =
    ludork::global::audio_manager_impl::audioImpl().voiceGeneration;
auto& musicGenerations =
    ludork::global::audio_manager_impl::audioImpl().musicGenerations;
auto& shuttingDown =
    ludork::global::audio_manager_impl::audioImpl().shuttingDown;
auto& audioMutex = ludork::global::audio_manager_impl::audioImpl().mutex;
auto& audioCreationCondition =
    ludork::global::audio_manager_impl::audioImpl().creationCondition;
auto& audioCreationsInFlight =
    ludork::global::audio_manager_impl::audioImpl().creationsInFlight;

void requireLogicThreadAudioLifecycle() {
    if (ludork::global::audio::isManagedAudioCallbackThread()) {
        throw std::logic_error(
            "Audio Manager lifecycle cannot change from an effect processor");
    }
}

std::string caseAlias(const std::string& value) {
    std::string upper = value;
    std::transform(upper.begin(), upper.end(), upper.begin(),
                   [](unsigned char character) {
                       return static_cast<char>(std::toupper(character));
                   });
    if (upper != value) {
        return upper;
    }
    std::string lower = value;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char character) {
                       return static_cast<char>(std::tolower(character));
                   });
    return lower;
}

SoundRecord* findSoundRecord(const sf::Sound* sound) {
    const auto iterator = std::find_if(sounds.begin(), sounds.end(),
                                       [sound](const SoundRecord& record) {
                                           return record.sound.get() == sound;
                                       });
    return iterator == sounds.end() ? nullptr : &*iterator;
}

MusicRecord* findMusicRecord(const sf::Music* music) {
    for (auto& [type, record] : musics) {
        static_cast<void>(type);
        if (record.music.get() == music) {
            return &record;
        }
    }
    return nullptr;
}

using FinishedSources =
    std::unordered_map<const sf::SoundSource*, std::uint64_t>;

template <typename Source>
void observeSource(Source& source, FinishedSources& finished,
                   const std::shared_ptr<sf::Transformable>& parent = nullptr,
                   std::optional<float> pitch = {}) {
    const auto sequence = source.playbackSequence();
    if (source.getStatus() != sf::SoundSource::Status::Stopped) {
        if (parent != nullptr) {
            source.setPosition(positionOf(parent));
        }
        if (pitch) {
            source.setPitch(*pitch);
        }
        return;
    }
    if (!source.wasExplicitlyStopped()) {
        source.notifyNaturalInputEnded();
    }
    if (source.isNaturalInputDrained()) {
        finished.emplace(&source, sequence);
    }
}

void stopSoundRecords(std::vector<SoundRecord>& records) {
    for (const SoundRecord& record : records) {
        record.sound->stop();
    }
    records.clear();
}

void stopVoiceRecord(VoiceRecord& record) {
    if (record.sound != nullptr) {
        record.sound->stop();
    }
    record = {};
}

void stopMusicRecord(MusicRecord& record) {
    if (record.music != nullptr) {
        record.music->stop();
        record.music.reset();
    }
    record = {};
}

}  // namespace

std::shared_ptr<sf::SoundBuffer> AudioManager::loadSound(
    const std::string& filePath) {
    AudioCreationScope creation(
        ludork::global::audio_manager_impl::audioImpl());
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        if (shuttingDown) {
            throw std::runtime_error("Audio manager is shutting down");
        }
        creation.activate();
    }
    return soundResources->loadWritable(filePath);
}

std::shared_ptr<SoundLoadRequest> AudioManager::requestSound(
    const std::string& filePath) {
    static_cast<void>(ludork::runtime::AssetPath::parse(filePath));
    const std::lock_guard lock(audioMutex);
    if (shuttingDown) {
        throw std::runtime_error("Audio manager is shutting down");
    }
    return soundResources->request(filePath);
}

std::shared_ptr<sf::Sound> AudioManager::playSoundAt(
    const std::string& filePath, const std::optional<sf::Vector2f>& position) {
    if (!position) {
        return playSound(filePath);
    }
    SoundFilter filter;
    filter.spatial = true;
    filter.position = sf::Vector3f{position->x, position->y, 0.f};
    filter.relativeToListener = false;
    return playSound(filePath, &filter);
}

std::shared_ptr<sf::Sound> AudioManager::playSound(
    const std::string& filePath, const SoundFilter* filter,
    const std::shared_ptr<sf::Transformable>& parent) {
    requireLogicThreadAudioLifecycle();
    static_cast<void>(ludork::runtime::AssetPath::parse(filePath));
    if (!AudioManager::getSoundOn()) {
        return nullptr;
    }
    AudioCreationScope creation(
        ludork::global::audio_manager_impl::audioImpl());
    AudioEffectAttacher effect;
    std::uint64_t generation = 0;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        if (shuttingDown) {
            return nullptr;
        }
        creation.activate();
        effect = soundEffect;
        generation = soundGeneration;
    }
    const std::shared_ptr<const sf::SoundBuffer> buffer =
        soundResources->acquirePlayback(filePath);
    const std::shared_ptr<ManagedSound> managedSound =
        std::make_shared<ManagedSound>(buffer);
    std::shared_ptr<AudioEffectControl> effectControl =
        attachEffect(*managedSound, effect);
    const float baseVolume =
        filter == nullptr ? managedSound->getVolume()
                          : filter->volume.value_or(managedSound->getVolume());
    const float basePitch =
        filter == nullptr ? 1.0f : filter->pitch.value_or(1.0f);
    if (filter != nullptr) {
        applySoundSettings(*managedSound, *filter);
    }
    if (parent != nullptr) {
        managedSound->setPosition(positionOf(parent));
    }
    if (parent == nullptr && !isSpatial(filter)) {
        managedSound->setSpatializationEnabled(false);
    }
    managedSound->setVolume(baseVolume * AudioManager::getSoundVolume() /
                            100.0f);
    managedSound->setPitch(basePitch * TimeManager::getSpeed());
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        if (shuttingDown || generation != soundGeneration) {
            return nullptr;
        }
        sounds.push_back({managedSound, parent, baseVolume, basePitch,
                          std::move(effectControl)});
    }
    return managedSound->startPlayback() ? managedSound : nullptr;
}

void AudioManager::setSoundParent(
    const std::shared_ptr<sf::Sound>& sound,
    const std::shared_ptr<sf::Transformable>& parent) {
    if (sound == nullptr) {
        return;
    }
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        SoundRecord* record = findSoundRecord(sound.get());
        if (record != nullptr) {
            record->parent = parent;
        }
    }
    if (parent != nullptr) {
        sound->setPosition(positionOf(parent));
    }
}

std::shared_ptr<sf::Sound> AudioManager::playVoice(
    const std::string& filePath, const SoundFilter* filter,
    const std::shared_ptr<sf::Transformable>& refActor, float minDistance) {
    requireLogicThreadAudioLifecycle();
    static_cast<void>(ludork::runtime::AssetPath::parse(filePath));
    AudioCreationScope creation(
        ludork::global::audio_manager_impl::audioImpl());
    AudioEffectAttacher effect;
    std::uint64_t generation;
    bool enabled = AudioManager::getVoiceOn();
    VoiceRecord previous;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        generation = ++voiceGeneration;
        previous = std::move(voice);
        voice = {};
        enabled = enabled && !shuttingDown;
        if (enabled) {
            creation.activate();
            effect = voiceEffect;
        }
    }
    stopVoiceRecord(previous);
    if (!enabled) {
        return nullptr;
    }
    const std::shared_ptr<const sf::SoundBuffer> buffer =
        soundResources->acquirePlayback(filePath);
    const std::shared_ptr<ManagedSound> activeVoice =
        std::make_shared<ManagedSound>(buffer);
    std::shared_ptr<AudioEffectControl> effectControl =
        attachEffect(*activeVoice, effect);
    const float baseVolume =
        filter == nullptr ? activeVoice->getVolume()
                          : filter->volume.value_or(activeVoice->getVolume());
    if (filter != nullptr) {
        applySoundSettings(*activeVoice, *filter);
        activeVoice->setPitch(filter->pitch.value_or(1.0f) *
                              TimeManager::getSpeed());
    }
    if (refActor != nullptr) {
        activeVoice->setSpatializationEnabled(true);
        activeVoice->setRelativeToListener(false);
        activeVoice->setMinDistance(minDistance);
        activeVoice->setPosition(positionOf(refActor));
    }
    if (refActor == nullptr && !isSpatial(filter)) {
        activeVoice->setSpatializationEnabled(false);
    }
    activeVoice->setVolume(baseVolume * AudioManager::getVoiceVolume() /
                           100.0f);
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        if (shuttingDown || generation != voiceGeneration) {
            return nullptr;
        }
        voice = {activeVoice, refActor, baseVolume, std::move(effectControl)};
    }
    return activeVoice->startPlayback() ? activeVoice : nullptr;
}

void AudioManager::setVoiceRefActor(
    const std::shared_ptr<sf::Sound>& activeVoice,
    const std::shared_ptr<sf::Transformable>& refActor, float minDistance) {
    if (activeVoice == nullptr || refActor == nullptr) {
        return;
    }
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        if (voice.sound == activeVoice) {
            voice.refActor = refActor;
        }
    }
    activeVoice->setSpatializationEnabled(true);
    activeVoice->setRelativeToListener(false);
    activeVoice->setMinDistance(minDistance);
    activeVoice->setPosition(positionOf(refActor));
}

std::shared_ptr<sf::Music> AudioManager::playMusic(const std::string& musicType,
                                                   const std::string& filePath,
                                                   const MusicFilter* filter) {
    requireLogicThreadAudioLifecycle();
    static_cast<void>(ludork::runtime::AssetPath::parse(filePath));
    stopMusic(musicType);
    const std::string alias = caseAlias(musicType);
    if (alias != musicType) {
        stopMusic(alias);
    }
    AudioCreationScope creation(
        ludork::global::audio_manager_impl::audioImpl());
    AudioEffectAttacher effect;
    std::uint64_t generation = 0;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        if (shuttingDown) {
            return nullptr;
        }
        creation.activate();
        effect = musicEffect;
        generation = musicGenerations[musicType];
    }
    const std::shared_ptr<ManagedMusic> managedMusic =
        std::make_shared<ManagedMusic>();
    if (!managedMusic->openFromAsset(filePath)) {
        throw std::runtime_error("Failed to load music from file: " + filePath);
    }
    std::shared_ptr<AudioEffectControl> effectControl =
        attachEffect(*managedMusic, effect);
    const float baseVolume =
        filter == nullptr ? managedMusic->getVolume()
                          : filter->volume.value_or(managedMusic->getVolume());
    if (filter != nullptr) {
        applyMusicSettings(*managedMusic, *filter);
        if (filter->pitch.has_value()) {
            managedMusic->setPitch(*filter->pitch);
        }
    } else {
        managedMusic->setSpatializationEnabled(false);
    }
    managedMusic->setVolume(AudioManager::getMusicOn()
                                ? baseVolume * AudioManager::getMusicVolume() /
                                      100.0f
                                : 0.0f);
    managedMusic->play();
    bool accepted = false;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        if (!shuttingDown && generation == musicGenerations[musicType] &&
            musics.find(musicType) == musics.end()) {
            musics.emplace(musicType,
                           MusicRecord{managedMusic, filePath, baseVolume,
                                       std::move(effectControl)});
            accepted = true;
        }
    }
    if (!accepted) {
        managedMusic->stop();
        return nullptr;
    }
    return managedMusic;
}

void AudioManager::stopSound() {
    requireLogicThreadAudioLifecycle();
    std::vector<SoundRecord> stopped;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        ++soundGeneration;
        stopped = std::move(sounds);
        sounds.clear();
    }
    stopSoundRecords(stopped);
}

void AudioManager::stopVoice() {
    requireLogicThreadAudioLifecycle();
    VoiceRecord stopped;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        ++voiceGeneration;
        stopped = std::move(voice);
        voice = {};
    }
    stopVoiceRecord(stopped);
}

void AudioManager::stopMusic(const std::string& musicType) {
    requireLogicThreadAudioLifecycle();
    MusicRecord stopped;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        ++musicGenerations[musicType];
        const auto iterator = musics.find(musicType);
        if (iterator != musics.end()) {
            stopped = std::move(iterator->second);
            musics.erase(iterator);
        }
    }
    stopMusicRecord(stopped);
}

void AudioManager::applySoundVolumes() {
    if (!AudioManager::getSoundOn()) {
        stopSound();
        return;
    }
    std::vector<std::pair<std::shared_ptr<sf::Sound>, float>> activeSounds;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        activeSounds.reserve(sounds.size());
        for (const SoundRecord& record : sounds) {
            activeSounds.emplace_back(record.sound, record.baseVolume);
        }
    }
    for (const auto& [sound, baseVolume] : activeSounds) {
        if (sound->getStatus() != sf::SoundSource::Status::Stopped) {
            sound->setVolume(baseVolume * AudioManager::getSoundVolume() /
                             100.0f);
        }
    }
}

void AudioManager::applyVoiceVolumes() {
    if (!AudioManager::getVoiceOn()) {
        stopVoice();
        return;
    }
    std::shared_ptr<sf::Sound> activeVoice;
    float baseVolume = 100.0f;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        activeVoice = voice.sound;
        baseVolume = voice.baseVolume;
    }
    if (activeVoice != nullptr &&
        activeVoice->getStatus() != sf::SoundSource::Status::Stopped) {
        activeVoice->setVolume(baseVolume * AudioManager::getVoiceVolume() /
                               100.0f);
    }
}

void AudioManager::applyMusicVolumes() {
    std::vector<std::pair<std::shared_ptr<sf::Music>, float>> activeMusics;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        activeMusics.reserve(musics.size());
        for (const auto& [musicType, record] : musics) {
            static_cast<void>(musicType);
            activeMusics.emplace_back(record.music, record.baseVolume);
        }
    }
    for (const auto& [music, baseVolume] : activeMusics) {
        if (music->getStatus() == sf::SoundSource::Status::Stopped) {
            continue;
        }
        music->setVolume(AudioManager::getMusicOn()
                             ? baseVolume * AudioManager::getMusicVolume() /
                                   100.0f
                             : 0.0f);
    }
}

void AudioManager::updateAllSoundPositions() {
    std::vector<std::pair<std::shared_ptr<sf::Sound>,
                          std::shared_ptr<sf::Transformable>>>
        positionedSounds;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        positionedSounds.reserve(sounds.size());
        for (const SoundRecord& record : sounds) {
            if (record.parent != nullptr) {
                positionedSounds.emplace_back(record.sound, record.parent);
            }
        }
    }
    for (const auto& [sound, parent] : positionedSounds) {
        if (sound->getStatus() != sf::SoundSource::Status::Stopped) {
            sound->setPosition(positionOf(parent));
        }
    }
}

void AudioManager::updateAllVoicePositions() {
    std::shared_ptr<sf::Sound> activeVoice;
    std::shared_ptr<sf::Transformable> refActor;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        activeVoice = voice.sound;
        refActor = voice.refActor;
    }
    if (activeVoice != nullptr && refActor != nullptr &&
        activeVoice->getStatus() != sf::SoundSource::Status::Stopped) {
        activeVoice->setPosition(positionOf(refActor));
    }
}

void AudioManager::setSoundFilter(const std::shared_ptr<sf::Sound>& sound,
                                  const SoundFilter& filter) {
    if (sound == nullptr) {
        return;
    }
    AudioManager::SoundCategory category =
        AudioManager::SoundCategory::Unmanaged;
    float baseVolume = sound->getVolume();
    float basePitch = sound->getPitch();
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        SoundRecord* record = findSoundRecord(sound.get());
        if (record != nullptr) {
            category = AudioManager::SoundCategory::Sound;
            if (filter.volume.has_value()) {
                record->baseVolume = *filter.volume;
            }
            if (filter.pitch.has_value()) {
                record->basePitch = *filter.pitch;
            }
            baseVolume = record->baseVolume;
            basePitch = record->basePitch;
        } else if (voice.sound == sound) {
            category = AudioManager::SoundCategory::Voice;
            if (filter.volume.has_value()) {
                voice.baseVolume = *filter.volume;
            }
            baseVolume = voice.baseVolume;
        }
    }
    applySoundSettings(*sound, filter);
    if (filter.volume.has_value()) {
        if (category == AudioManager::SoundCategory::Sound) {
            if (!AudioManager::getSoundOn()) {
                sound->stop();
            } else {
                sound->setVolume(baseVolume * AudioManager::getSoundVolume() /
                                 100.0f);
            }
        } else if (category == AudioManager::SoundCategory::Voice) {
            if (!AudioManager::getVoiceOn()) {
                sound->stop();
            } else {
                sound->setVolume(baseVolume * AudioManager::getVoiceVolume() /
                                 100.0f);
            }
        } else {
            sound->setVolume(*filter.volume);
        }
    }
    if (category == AudioManager::SoundCategory::Sound) {
        sound->setPitch(basePitch * TimeManager::getSpeed());
    } else if (category == AudioManager::SoundCategory::Voice) {
        if (filter.pitch.has_value()) {
            sound->setPitch(*filter.pitch);
        }
    } else {
        sound->setPitch(filter.pitch.value_or(1.0f) * TimeManager::getSpeed());
    }
}

void AudioManager::setVoiceFilter(const std::shared_ptr<sf::Sound>& activeVoice,
                                  const SoundFilter& filter) {
    bool isActive = false;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        isActive = activeVoice != nullptr && activeVoice == voice.sound;
    }
    if (isActive) {
        setSoundFilter(activeVoice, filter);
    }
}

void AudioManager::setMusicFilter(const std::shared_ptr<sf::Music>& music,
                                  const MusicFilter& filter) {
    if (music == nullptr) {
        return;
    }
    float baseVolume = music->getVolume();
    bool isManaged = false;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        MusicRecord* record = findMusicRecord(music.get());
        if (record != nullptr) {
            isManaged = true;
            if (filter.volume.has_value()) {
                record->baseVolume = *filter.volume;
            }
            baseVolume = record->baseVolume;
        }
    }
    applyMusicSettings(*music, filter);
    if (filter.volume.has_value()) {
        music->setVolume(isManaged && AudioManager::getMusicOn()
                             ? baseVolume * AudioManager::getMusicVolume() /
                                   100.0f
                         : isManaged ? 0.0f
                                     : *filter.volume);
    }
    if (filter.pitch.has_value()) {
        music->setPitch(*filter.pitch);
    }
}

void AudioManager::setEffect(const std::string& audioType,
                             AudioEffectAttacher effect) {
    requireLogicThreadAudioLifecycle();
    AudioEffectAttacher previous;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        if (shuttingDown) {
            throw std::runtime_error("Audio manager is shutting down");
        }
        if (audioType == "Sound") {
            previous = std::move(soundEffect);
            soundEffect = std::move(effect);
        } else if (audioType == "Voice") {
            previous = std::move(voiceEffect);
            voiceEffect = std::move(effect);
        } else if (audioType == "Music") {
            previous = std::move(musicEffect);
            musicEffect = std::move(effect);
        } else {
            throw std::invalid_argument("Unknown audio type: " + audioType);
        }
    }
}

std::size_t AudioManager::getMemory() {
    const std::lock_guard<std::recursive_mutex> lock(audioMutex);
    const std::size_t resourceMemory =
        soundResources ? sizeof(*soundResources) + soundResources->getMemory()
                       : 0;
    return resourceMemory + sizeof(soundResources) + sizeof(sounds) +
           sizeof(voice) + sizeof(musics) + sounds.size() * sizeof(sf::Sound) +
           musics.size() * sizeof(sf::Music);
}

void AudioManager::initialize(lua_State* state) {
    ludork::global::audio::initializeAudioEffectLuaRuntime(state);
    const std::lock_guard<std::recursive_mutex> lock(audioMutex);
    if (audioDeviceLease == nullptr) {
        audioDeviceLease = std::make_unique<AudioDeviceLease>();
    }
    if (!soundResources) {
        soundResources = std::make_shared<
            ludork::global::audio_manager_impl::ResourceImpl>();
    }
    shuttingDown = false;
}

void AudioManager::update() {
    ludork::global::audio::throwDeferredAudioEffectError();
    std::vector<SoundRecord> observedSounds;
    VoiceRecord observedVoice;
    std::vector<std::shared_ptr<ManagedMusic>> observedMusics;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        if (sounds.empty() && voice.sound == nullptr && musics.empty()) {
            return;
        }
        observedSounds = sounds;
        observedVoice = voice;
        observedMusics.reserve(musics.size());
        for (const auto& [musicType, record] : musics) {
            static_cast<void>(musicType);
            observedMusics.push_back(record.music);
        }
    }
    FinishedSources finished;
    const float speed = TimeManager::getSpeed();
    for (const SoundRecord& record : observedSounds) {
        observeSource(*record.sound, finished, record.parent,
                      record.basePitch * speed);
    }
    if (observedVoice.sound) {
        observeSource(*observedVoice.sound, finished, observedVoice.refActor);
    }
    for (const auto& music : observedMusics) {
        observeSource(*music, finished);
    }
    if (finished.empty()) {
        return;
    }
    const auto canRelease = [&](const auto& source) {
        const auto found = finished.find(source.get());
        // The snapshot and the live record each hold one reference.
        return found != finished.end() &&
               (source->wasExplicitlyStopped() || source.use_count() == 2) &&
               source->playbackSequence() == found->second;
    };
    std::vector<SoundRecord> retiredSounds;
    VoiceRecord retiredVoice;
    std::vector<MusicRecord> retiredMusics;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        std::erase_if(sounds, [&](SoundRecord& record) {
            if (!canRelease(record.sound)) {
                return false;
            }
            retiredSounds.push_back(std::move(record));
            return true;
        });
        if (voice.sound && canRelease(voice.sound)) {
            retiredVoice = std::move(voice);
            voice = {};
        }
        std::erase_if(musics, [&](auto& entry) {
            if (!canRelease(entry.second.music)) {
                return false;
            }
            retiredMusics.push_back(std::move(entry.second));
            return true;
        });
    }
}

void AudioManager::stopAll() {
    std::vector<SoundRecord> stoppedSounds;
    VoiceRecord stoppedVoice;
    std::vector<MusicRecord> stoppedMusics;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        ++soundGeneration;
        ++voiceGeneration;
        for (auto& [musicType, generation] : musicGenerations) {
            static_cast<void>(musicType);
            ++generation;
        }
        stoppedSounds = std::move(sounds);
        sounds.clear();
        stoppedVoice = std::move(voice);
        voice = {};
        stoppedMusics.reserve(musics.size());
        for (auto& [musicType, record] : musics) {
            static_cast<void>(musicType);
            stoppedMusics.push_back(std::move(record));
        }
        musics.clear();
    }
    stopSoundRecords(stoppedSounds);
    stopVoiceRecord(stoppedVoice);
    for (MusicRecord& record : stoppedMusics) {
        stopMusicRecord(record);
    }
}

void AudioManager::shutdown() noexcept {
    std::unique_ptr<AudioDeviceLease> stoppedAudioDeviceLease;
    std::shared_ptr<ludork::global::audio_manager_impl::ResourceImpl>
        stoppedResources;
    std::vector<SoundRecord> stoppedSounds;
    VoiceRecord stoppedVoice;
    std::vector<MusicRecord> stoppedMusics;
    AudioEffectAttacher stoppedSoundEffect;
    AudioEffectAttacher stoppedVoiceEffect;
    AudioEffectAttacher stoppedMusicEffect;
    {
        const std::lock_guard<std::recursive_mutex> lock(audioMutex);
        shuttingDown = true;
        ++soundGeneration;
        ++voiceGeneration;
        for (auto& [musicType, generation] : musicGenerations) {
            static_cast<void>(musicType);
            ++generation;
        }
        stoppedSounds = std::move(sounds);
        sounds.clear();
        stoppedVoice = std::move(voice);
        voice = {};
        stoppedMusics.reserve(musics.size());
        for (auto& [musicType, record] : musics) {
            static_cast<void>(musicType);
            stoppedMusics.push_back(std::move(record));
        }
        musics.clear();
        stoppedSoundEffect = std::move(soundEffect);
        stoppedVoiceEffect = std::move(voiceEffect);
        stoppedMusicEffect = std::move(musicEffect);
    }
    stopSoundRecords(stoppedSounds);
    stopVoiceRecord(stoppedVoice);
    for (MusicRecord& record : stoppedMusics) {
        stopMusicRecord(record);
    }
    stoppedSoundEffect = {};
    stoppedVoiceEffect = {};
    stoppedMusicEffect = {};
    {
        std::unique_lock<std::recursive_mutex> lock(audioMutex);
        audioCreationCondition.wait(lock, [] {
            return audioCreationsInFlight == 0;
        });
        stoppedResources = std::move(soundResources);
        musicGenerations.clear();
        stoppedAudioDeviceLease = std::move(audioDeviceLease);
    }
    if (stoppedResources) {
        stoppedResources->finishRequests();
    }
    ludork::global::audio::shutdownAudioEffectLuaRuntime();
}

bool AudioManager::getMusicOn() {
    return ludork::global::AudioConfig::getMusicOn();
}

void AudioManager::setMusicOn(bool value) {
    ludork::global::AudioConfig::setMusicOn(value);
}

void AudioManager::saveMusicOn(bool value) {
    ludork::global::AudioConfig::saveMusicOn(value);
}

bool AudioManager::getSoundOn() {
    return ludork::global::AudioConfig::getSoundOn();
}

void AudioManager::setSoundOn(bool value) {
    ludork::global::AudioConfig::setSoundOn(value);
}

void AudioManager::saveSoundOn(bool value) {
    ludork::global::AudioConfig::saveSoundOn(value);
}

bool AudioManager::getVoiceOn() {
    return ludork::global::AudioConfig::getVoiceOn();
}

void AudioManager::setVoiceOn(bool value) {
    ludork::global::AudioConfig::setVoiceOn(value);
}

void AudioManager::saveVoiceOn(bool value) {
    ludork::global::AudioConfig::saveVoiceOn(value);
}

float AudioManager::getMusicVolume() {
    return ludork::global::AudioConfig::getMusicVolume();
}

void AudioManager::setMusicVolume(float value) {
    ludork::global::AudioConfig::setMusicVolume(value);
}

void AudioManager::saveMusicVolume(float value) {
    ludork::global::AudioConfig::saveMusicVolume(value);
}

float AudioManager::getSoundVolume() {
    return ludork::global::AudioConfig::getSoundVolume();
}

void AudioManager::setSoundVolume(float value) {
    ludork::global::AudioConfig::setSoundVolume(value);
}

void AudioManager::saveSoundVolume(float value) {
    ludork::global::AudioConfig::saveSoundVolume(value);
}

float AudioManager::getVoiceVolume() {
    return ludork::global::AudioConfig::getVoiceVolume();
}

void AudioManager::setVoiceVolume(float value) {
    ludork::global::AudioConfig::setVoiceVolume(value);
}

void AudioManager::saveVoiceVolume(float value) {
    ludork::global::AudioConfig::saveVoiceVolume(value);
}
