#pragma once

#include "../app/PlatformBridge.hpp"
#include "../engine/GameTypes.hpp"
#include <array>
#include <cstdint>
#include <mutex>
#include <vector>

namespace axolotl {

class PcmAudioMixer {
public:
    static constexpr int kSampleRate = 22050;
    static constexpr int kMaxVoices = 24;

    void init(PlatformBridge& bridge);
    void setEnabled(bool enabled);
    bool isEnabled() const;

    void playButton();
    void playAxolotlTap();
    void playVictory();
    void playLose();
    void playEatBloop(int step, int maxBites);
    void playCue(SoundCue cue, int step, int maxBites);

    // Called from audio output thread; zero heap allocations.
    void renderStereoFrames(int16_t* outInterleaved, int frameCount);

private:
    struct Voice {
        const std::vector<int16_t>* clip = nullptr;
        double cursor = 0.0;
        double rate = 1.0;
        float gain = 1.0f;
        bool active = false;
    };

    mutable std::mutex mutex_;
    bool enabled_ = true;

    std::vector<int16_t> sfxButton_;
    std::vector<int16_t> sfxVictory_;
    std::vector<int16_t> sfxLose_;
    std::vector<int16_t> sfxTap_;
    std::vector<int16_t> sfxEatBloop_;
    std::vector<int16_t> sfxSplash_;
    std::vector<int16_t> sfxDock_;

    std::array<Voice, kMaxVoices> voices_{};

    bool loadWavAsset(PlatformBridge& bridge, const char* path, std::vector<int16_t>& outMono);
    void synthClip(float durationSec, std::vector<int16_t>& outMono, float (*fn)(float));
    void triggerClip(const std::vector<int16_t>* clip, float gain, float pitchMultiplier);
};

}  // namespace axolotl
