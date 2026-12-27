//
// Created by abc17 on 2026/7/21.
//

#include "AudioPlayer.h"

#include <algorithm>

AudioPlayer& AudioPlayer::getInstance() {
    static AudioPlayer audioPlayer;
    return audioPlayer;
}

AudioPlayer::~AudioPlayer() {
    shutdown(); // 幂等兜底：若宿主已在 SDL_Quit 前调用过 shutdown()，这里空转返回
}

void AudioPlayer::shutdown() {
    auto& self = getInstance();
    // 先销毁所有轨道再销毁其引用的 MIX_Audio，最后释放 mixer，保证无悬空输入引用。
    auto safeDestroyTrack = [](MIX_Track* t) {
        if (t != nullptr) MIX_DestroyTrack(t);
    };
    safeDestroyTrack(self.legacyTrack);
    safeDestroyTrack(self.bgmTrack);
    self.legacyTrack = nullptr;
    self.bgmTrack = nullptr;
    for (MIX_Track* t : self.sfxTracks) safeDestroyTrack(t);
    self.sfxTracks.clear();
    self.sfxCursor = 0;
    for (auto& [path, audio] : self.audioCache) {
        if (audio != nullptr) MIX_DestroyAudio(audio);
    }
    self.audioCache.clear();
    if (self.mixer != nullptr) {
        MIX_DestroyMixer(self.mixer);
        self.mixer = nullptr;
    }
    if (self.mixInitDone) {
        MIX_Quit();
        self.mixInitDone = false;
    }
}

float AudioPlayer::clampGain(float gain) {
    return std::clamp(gain, 0.0f, 1.0f);
}

void AudioPlayer::init() {
    auto& self = getInstance();
    if (self.mixer != nullptr) {
        return; // 幂等：重复初始化不重建 mixer
    }
    // 不要设置 SDL_HINT_MAIN_CALLBACK_RATE：它会限制 SDL_AppIterate 的调用频率（如设为 "5" 会让整个游戏主循环只有 5 FPS）。
    if (MIX_Init()) {
        self.mixInitDone = true;
    } else {
        SDL_Log("Couldn't initialize SDL_mixer: %s", SDL_GetError());
    }

    self.mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (!self.mixer) {
        SDL_Log("Couldn't create mixer: %s", SDL_GetError());
        return;
    }
    self.legacyTrack = MIX_CreateTrack(self.mixer);
    self.bgmTrack = MIX_CreateTrack(self.mixer);
    for (int i = 0; i < SFX_POOL_SIZE; ++i) {
        if (MIX_Track* t = MIX_CreateTrack(self.mixer)) {
            self.sfxTracks.push_back(t);
        }
    }
}

MIX_Audio* AudioPlayer::loadAudioCached(const char* file) {
    if (file == nullptr || mixer == nullptr) return nullptr;
    const std::string key(file);
    if (const auto it = audioCache.find(key); it != audioCache.end()) {
        return it->second;
    }
    MIX_Audio* audio = MIX_LoadAudio(mixer, file, true);
    if (!audio) {
        SDL_Log("Couldn't load audio from %s: %s", file, SDL_GetError());
        return nullptr;
    }
    audioCache.emplace(key, audio);
    return audio;
}

bool AudioPlayer::playOnTrack(MIX_Track* track, const char* file, float gain, int loops) {
    if (track == nullptr || mixer == nullptr || file == nullptr) {
        SDL_Log("Cannot play %s: mixer or track is not initialized", file != nullptr ? file : "(null)");
        return false;
    }
    MIX_Audio* audio = loadAudioCached(file);
    if (audio == nullptr) return false;

    MIX_StopTrack(track, 0);
    MIX_SetTrackAudio(track, audio);
    MIX_SetTrackGain(track, clampGain(gain));
    if (loops != 0) MIX_SetTrackLoops(track, loops); // 停止状态下部分实现忽略 SetTrackLoops，循环数仍写进 Play properties

    SDL_PropertiesID options = SDL_CreateProperties();
    if (options != 0) {
        SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOPS_NUMBER, loops);
    }
    const bool ok = MIX_PlayTrack(track, options);
    if (options != 0) SDL_DestroyProperties(options);
    return ok;
}

void AudioPlayer::loadAndPlay(const char* file) {
    auto& self = getInstance();
    if (self.mixer == nullptr) {
        SDL_Log("Cannot play %s: mixer is not initialized", file != nullptr ? file : "(null)");
        return;
    }
    if (self.legacyTrack == nullptr) return;
    self.playOnTrack(self.legacyTrack, file, 1.0f, 0);
}

bool AudioPlayer::playBgm(const char* file, float gain, int loops) {
    auto& self = getInstance();
    if (self.mixer == nullptr || self.bgmTrack == nullptr) {
        SDL_Log("Cannot play BGM %s: mixer is not initialized", file != nullptr ? file : "(null)");
        return false;
    }
    return self.playOnTrack(self.bgmTrack, file, gain, loops);
}

void AudioPlayer::stopBgm() {
    auto& self = getInstance();
    if (self.bgmTrack != nullptr) MIX_StopTrack(self.bgmTrack, 0);
}

void AudioPlayer::setBgmGain(float gain) {
    auto& self = getInstance();
    if (self.bgmTrack != nullptr) MIX_SetTrackGain(self.bgmTrack, clampGain(gain));
}

bool AudioPlayer::isBgmPlaying() {
    auto& self = getInstance();
    return self.bgmTrack != nullptr && MIX_TrackPlaying(self.bgmTrack);
}

bool AudioPlayer::playSfx(const char* file, float gain) {
    auto& self = getInstance();
    if (self.mixer == nullptr || self.sfxTracks.empty()) {
        SDL_Log("Cannot play SFX %s: mixer is not initialized", file != nullptr ? file : "(null)");
        return false;
    }
    // 优先找空闲轨道；全忙时抢占游标所在轨道实现自然轮转
    for (size_t i = 0; i < self.sfxTracks.size(); ++i) {
        const size_t idx = (self.sfxCursor + i) % self.sfxTracks.size();
        if (!MIX_TrackPlaying(self.sfxTracks[idx])) {
            self.sfxCursor = (idx + 1) % self.sfxTracks.size();
            return self.playOnTrack(self.sfxTracks[idx], file, gain, 0);
        }
    }
    MIX_Track* target = self.sfxTracks[self.sfxCursor];
    self.sfxCursor = (self.sfxCursor + 1) % self.sfxTracks.size();
    return self.playOnTrack(target, file, gain, 0);
}

void AudioPlayer::stopAllSfx() {
    auto& self = getInstance();
    for (MIX_Track* t : self.sfxTracks) {
        if (t != nullptr) MIX_StopTrack(t, 0);
    }
}

void AudioPlayer::setMasterGain(float gain) {
    auto& self = getInstance();
    if (self.mixer != nullptr) MIX_SetMixerGain(self.mixer, clampGain(gain));
}
