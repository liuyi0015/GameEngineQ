//
// Created by abc17 on 2026/7/21.
//

#ifndef GAMEENGINE_AUDIOPLAYER_H
#define GAMEENGINE_AUDIOPLAYER_H

#include "SDL3_mixer/SDL_mixer.h"

class AudioPlayer {
private:
    AudioPlayer()=default;
public:
    static AudioPlayer& getInstance();
    static void init();
    static void loadAndPlay(const char* file);
};


#endif //GAMEENGINE_AUDIOPLAYER_H
