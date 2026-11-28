#include "audio.hpp"

#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace {
constexpr int sampleRate = 22050;

struct Note {
    double frequency;
    int durationMs;
};

using Samples = std::vector<std::int16_t>;

Samples synthesize(std::initializer_list<Note> notes, double volume) {
    Samples samples;
    for (const auto& note : notes) {
        const int frames = sampleRate * note.durationMs / 1000;
        for (int frame = 0; frame < frames; ++frame) {
            const double phase = 6.283185307 * note.frequency * frame / sampleRate;
            const double envelope = std::min({1.0, frame / 100.0, (frames - frame) / 240.0});
            const double tone = std::sin(phase) + 0.16 * std::sin(2.0 * phase);
            samples.push_back(static_cast<std::int16_t>(volume * envelope * tone));
        }
    }
    return samples;
}

class Channel {
public:
    ~Channel() { stop(); }

    void start(Samples& samples, bool loop) {
        stop();
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 1;
        format.nSamplesPerSec = sampleRate;
        format.wBitsPerSample = 16;
        format.nBlockAlign = sizeof(std::int16_t);
        format.nAvgBytesPerSec = sampleRate * format.nBlockAlign;
        if (waveOutOpen(&device_, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            device_ = nullptr;
            return;
        }
        buffer_.lpData = reinterpret_cast<LPSTR>(samples.data());
        buffer_.dwBufferLength = static_cast<DWORD>(samples.size() * sizeof(std::int16_t));
        if (loop) {
            buffer_.dwFlags = WHDR_BEGINLOOP | WHDR_ENDLOOP;
            buffer_.dwLoops = 0xFFFFFFFF;
        }
        if (waveOutPrepareHeader(device_, &buffer_, sizeof(buffer_)) != MMSYSERR_NOERROR ||
            waveOutWrite(device_, &buffer_, sizeof(buffer_)) != MMSYSERR_NOERROR) {
            stop();
        }
    }

    void stop() {
        if (!device_) {
            return;
        }
        waveOutReset(device_);
        if (buffer_.dwFlags & WHDR_PREPARED) {
            waveOutUnprepareHeader(device_, &buffer_, sizeof(buffer_));
        }
        waveOutClose(device_);
        device_ = nullptr;
        buffer_ = {};
    }

private:
    HWAVEOUT device_ = nullptr;
    WAVEHDR buffer_{};
};
}

struct Audio::Channels {
    std::array<Samples, 5> effects{
        synthesize({{550, 38}}, 2400),
        synthesize({{392, 80}, {523, 80}, {659, 160}}, 3400),
        synthesize({{740, 56}, {988, 100}}, 3500),
        synthesize({{196, 90}, {131, 120}, {0, 65}, {220, 130}, {165, 210}}, 4300),
        synthesize({{392, 90}, {523, 90}, {659, 90}, {784, 260}}, 4200),
    };
    Samples melody = synthesize({
        {262, 240}, {330, 240}, {392, 240}, {330, 240},
        {294, 240}, {349, 240}, {440, 240}, {349, 240},
        {262, 240}, {330, 240}, {392, 240}, {523, 240},
        {440, 240}, {392, 240}, {330, 240}, {0, 240},
    }, 1000);
    Channel effectsChannel;
    Channel musicChannel;
    bool musicPlaying = false;
};

Audio::Audio() : channels_(std::make_unique<Channels>()) {}
Audio::~Audio() = default;

void Audio::play(Cue cue) {
    channels_->effectsChannel.start(channels_->effects[static_cast<std::size_t>(cue)], false);
}

void Audio::setMusic(bool playing) {
    if (channels_->musicPlaying == playing) {
        return;
    }
    channels_->musicPlaying = playing;
    if (playing) {
        channels_->musicChannel.start(channels_->melody, true);
    } else {
        channels_->musicChannel.stop();
    }
}
