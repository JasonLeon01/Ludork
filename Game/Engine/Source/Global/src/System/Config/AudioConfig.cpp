#include <AudioConfig.hpp>
#include "ConfigStoreImpl.hpp"

#include <Manager/AudioManager.hpp>
#include <algorithm>

namespace ludork::global {

namespace {

bool musicOn = true;
bool soundOn = true;
bool voiceOn = true;
float musicVolume = 100.0f;
float soundVolume = 100.0f;
float voiceVolume = 100.0f;
bool initialized = false;

float clampVolume(float volume) {
    return std::clamp(volume, 0.0f, 100.0f);
}

}  // namespace

void AudioConfig::initialize() {
    musicOn = system_impl::ConfigStoreImpl::data()
                  .getBoolean("Main", "musicOn")
                  .value_or(musicOn);
    soundOn = system_impl::ConfigStoreImpl::data()
                  .getBoolean("Main", "soundOn")
                  .value_or(soundOn);
    voiceOn = system_impl::ConfigStoreImpl::data()
                  .getBoolean("Main", "voiceOn")
                  .value_or(voiceOn);
    musicVolume =
        clampVolume(static_cast<float>(system_impl::ConfigStoreImpl::data()
                                           .getFloat("Main", "musicVolume")
                                           .value_or(musicVolume)));
    soundVolume =
        clampVolume(static_cast<float>(system_impl::ConfigStoreImpl::data()
                                           .getFloat("Main", "soundVolume")
                                           .value_or(soundVolume)));
    voiceVolume =
        clampVolume(static_cast<float>(system_impl::ConfigStoreImpl::data()
                                           .getFloat("Main", "voiceVolume")
                                           .value_or(voiceVolume)));
    initialized = true;
}

void AudioConfig::shutdown() noexcept {
    initialized = false;
    musicOn = true;
    soundOn = true;
    voiceOn = true;
    musicVolume = 100.0f;
    soundVolume = 100.0f;
    voiceVolume = 100.0f;
}

bool AudioConfig::getMusicOn() {
    return musicOn;
}

void AudioConfig::setMusicOn(bool value) {
    musicOn = value;
    saveMusicOn(value);
    if (initialized) {
        AudioManager::applyMusicVolumes();
    }
}

void AudioConfig::saveMusicOn(bool value) {
    system_impl::ConfigStoreImpl::setIniData("musicOn", value);
}

bool AudioConfig::getSoundOn() {
    return soundOn;
}

void AudioConfig::setSoundOn(bool value) {
    soundOn = value;
    saveSoundOn(value);
    if (initialized) {
        if (soundOn) {
            AudioManager::applySoundVolumes();
        } else {
            AudioManager::stopSound();
        }
    }
}

void AudioConfig::saveSoundOn(bool value) {
    system_impl::ConfigStoreImpl::setIniData("soundOn", value);
}

bool AudioConfig::getVoiceOn() {
    return voiceOn;
}

void AudioConfig::setVoiceOn(bool value) {
    voiceOn = value;
    saveVoiceOn(value);
    if (initialized) {
        if (voiceOn) {
            AudioManager::applyVoiceVolumes();
        } else {
            AudioManager::stopVoice();
        }
    }
}

void AudioConfig::saveVoiceOn(bool value) {
    system_impl::ConfigStoreImpl::setIniData("voiceOn", value);
}

float AudioConfig::getMusicVolume() {
    return musicVolume;
}

void AudioConfig::setMusicVolume(float value) {
    musicVolume = clampVolume(value);
    saveMusicVolume(musicVolume);
    if (initialized) {
        AudioManager::applyMusicVolumes();
    }
}

void AudioConfig::saveMusicVolume(float value) {
    system_impl::ConfigStoreImpl::setIniData("musicVolume", clampVolume(value));
}

float AudioConfig::getSoundVolume() {
    return soundVolume;
}

void AudioConfig::setSoundVolume(float value) {
    soundVolume = clampVolume(value);
    saveSoundVolume(soundVolume);
    if (initialized) {
        AudioManager::applySoundVolumes();
    }
}

void AudioConfig::saveSoundVolume(float value) {
    system_impl::ConfigStoreImpl::setIniData("soundVolume", clampVolume(value));
}

float AudioConfig::getVoiceVolume() {
    return voiceVolume;
}

void AudioConfig::setVoiceVolume(float value) {
    voiceVolume = clampVolume(value);
    saveVoiceVolume(voiceVolume);
    if (initialized) {
        AudioManager::applyVoiceVolumes();
    }
}

void AudioConfig::saveVoiceVolume(float value) {
    system_impl::ConfigStoreImpl::setIniData("voiceVolume", clampVolume(value));
}

}  // namespace ludork::global
