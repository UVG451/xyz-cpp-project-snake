#pragma once

#include <memory>

class Audio {
public:
    enum class Cue { menu, start, apple, collision, finish };
    Audio();
    ~Audio();
    void play(Cue cue);
    void setMusic(bool playing);

private:
    struct Channels;
    std::unique_ptr<Channels> channels_;
};
