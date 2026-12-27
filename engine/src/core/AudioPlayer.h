//
// Created by abc17 on 2026/7/21.
//

#ifndef GAMEENGINE_AUDIOPLAYER_H
#define GAMEENGINE_AUDIOPLAYER_H

#include <string>
#include "../Config.h"
#include <unordered_map>
#include <vector>

#include "SDL3_mixer/SDL_mixer.h"

// 轻量多轨音频播放器（单例）：
// - 1 条独立 BGM 轨（支持循环与增益调节）+ kSfxPoolSize 条音效池轨（默认 16，改 engine/src/Config.h；多音效同时播放互不抢占）。
// - 保留旧接口 init / loadAndPlay 兼容：loadAndPlay 仍播放到兼容轨（重复调用会覆盖上一次 loadAndPlay）。
// - 无音频设备 / 未初始化时安全降级为打印日志并返回失败，不崩溃。
class AudioPlayer {
private:
    static constexpr int SFX_POOL_SIZE = static_cast<int>(engine::config::kSfxPoolSize);

    MIX_Mixer* mixer = nullptr;
    bool mixInitDone = false;
    // 旧接口兼容轨
    MIX_Track* legacyTrack = nullptr;
    // BGM 独立轨
    MIX_Track* bgmTrack = nullptr;
    // 音效池：轮转复用空闲轨道，池满时抢占下一条轮转轨道
    std::vector<MIX_Track*> sfxTracks;
    size_t sfxCursor = 0;
    // 已加载音频按文件路径缓存，避免重复音效每次重新解码文件
    std::unordered_map<std::string, MIX_Audio*> audioCache;

    AudioPlayer() = default;

    MIX_Audio* loadAudioCached(const char* file);
    bool playOnTrack(MIX_Track* track, const char* file, float gain, int loops);
    static float clampGain(float gain);

public:
    AudioPlayer(const AudioPlayer&) = delete;
    AudioPlayer& operator=(const AudioPlayer&) = delete;
    ~AudioPlayer();

    static AudioPlayer& getInstance();
    static void init();
    // 显式释放轨道/音频缓存/mixer 并配对 MIX_Quit（幂等）。必须在 SDL_Quit() 之前由宿主调用，避免静态单例拖到 SDL_Quit 后析构访问已销毁的 SDL 锁。
    static void shutdown();
    static void loadAndPlay(const char* file);

    // BGM：loops = -1 无限循环（默认），0 播放一次；gain ∈ [0,1]
    static bool playBgm(const char* file, float gain = 1.0f, int loops = -1);
    static void stopBgm();
    static void setBgmGain(float gain);
    static bool isBgmPlaying();

    // 音效：可在多条轨上同时叠加播放，返回是否成功开始播放
    static bool playSfx(const char* file, float gain = 1.0f);
    static void stopAllSfx();
    static void setMasterGain(float gain);
};


#endif //GAMEENGINE_AUDIOPLAYER_H
