#pragma once

namespace ludork::global {

class AudioConfig {
public:
    static void initialize();
    static void shutdown() noexcept;
    static bool getMusicOn();
    static void setMusicOn(bool value);
    static void saveMusicOn(bool value);
    static bool getSoundOn();
    static void setSoundOn(bool value);
    static void saveSoundOn(bool value);
    static bool getVoiceOn();
    static void setVoiceOn(bool value);
    static void saveVoiceOn(bool value);
    static float getMusicVolume();
    static void setMusicVolume(float value);
    static void saveMusicVolume(float value);
    static float getSoundVolume();
    static void setSoundVolume(float value);
    static void saveSoundVolume(float value);
    static float getVoiceVolume();
    static void setVoiceVolume(float value);
    static void saveVoiceVolume(float value);
};

}  // namespace ludork::global
