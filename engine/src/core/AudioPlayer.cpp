//
// Created by abc17 on 2026/7/21.
//

#include "AudioPlayer.h"

namespace {
    MIX_Mixer* mixer = nullptr;
    MIX_Track* track = nullptr;
    MIX_Audio* audio = nullptr;
}

AudioPlayer& AudioPlayer::getInstance() {
    static AudioPlayer audioPlayer;
    return audioPlayer;
}

void AudioPlayer::init() {
    /* this doesn't have to run very much, so give up tons of CPU time between iterations. */
    SDL_SetHint(SDL_HINT_MAIN_CALLBACK_RATE, "5");

    if (!MIX_Init()) {
        SDL_Log("Couldn't initialize SDL_mixer: %s", SDL_GetError());
    }

    mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (!mixer) {
        SDL_Log("Couldn't create mixer: %s", SDL_GetError());
    }
}

void AudioPlayer::loadAndPlay(const char* file) {
    if (!mixer) {
        SDL_Log("Cannot play %s: mixer is not initialized", file);
        return;
    }

    audio = MIX_LoadAudio(mixer, file, true);
    if (!audio) {
        SDL_Log("Couldn't load audio from %s: %s", file, SDL_GetError());
        return;
    }

    track = MIX_CreateTrack(mixer);
    if (!track) {
        SDL_Log("Couldn't create track: %s", SDL_GetError());
        return;
    }
    MIX_SetTrackAudio(track, audio);
    MIX_PlayTrack(track, 0);
}
