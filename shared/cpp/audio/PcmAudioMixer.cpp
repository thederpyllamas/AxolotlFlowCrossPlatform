#include "PcmAudioMixer.hpp"
#include "../math/Math3D.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace axolotl {
namespace {

constexpr double kPiAudio = 3.14159265358979323846;

inline uint16_t readU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t readU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

float synthPopFn(float t) {
    float freq = 520.0f + 260.0f * (1.0f - t / 0.14f);
    return std::sin(static_cast<float>(2.0 * kPiAudio) * freq * t) * std::exp(-t * 24.0f);
}

float synthLaunchFn(float t) {
    float freq = 260.0f + 380.0f * (t / 0.16f);
    return std::sin(static_cast<float>(2.0 * kPiAudio) * freq * t) * std::exp(-t * 15.0f);
}

float synthTongueFn(float t) {
    float freq = 760.0f + 420.0f * (t / 0.08f);
    return std::sin(static_cast<float>(2.0 * kPiAudio) * freq * t) * std::exp(-t * 32.0f) * 0.55f;
}

float synthSplashFn(float t) {
    float base = std::sin(static_cast<float>(2.0 * kPiAudio) * (240.0f + 220.0f * std::sin(t * 25.0f)) * t);
    float bubble = std::sin(static_cast<float>(2.0 * kPiAudio) * (580.0f + 320.0f * t) * t) * 0.4f;
    return (base + bubble) * std::exp(-t * 9.5f);
}

float synthDockFn(float t) {
    return std::sin(static_cast<float>(2.0 * kPiAudio) * 370.0f * t) * std::exp(-t * 20.0f) * 0.65f;
}

float synthWinFn(float t) {
    float note = 1046.5f;
    if (t < 0.12f) note = 523.25f;
    else if (t < 0.24f) note = 659.25f;
    else if (t < 0.36f) note = 783.99f;
    float localT = std::fmod(t, 0.12f);
    return std::sin(static_cast<float>(2.0 * kPiAudio) * note * t) * std::exp(-localT * 8.0f);
}

float synthJamFn(float t) {
    float s1 = std::sin(static_cast<float>(2.0 * kPiAudio) * 220.0f * t);
    float s2 = std::sin(static_cast<float>(2.0 * kPiAudio) * 277.0f * t);
    return (s1 + s2) * 0.45f * std::exp(-t * 7.0f);
}

}  // namespace

void PcmAudioMixer::synthClip(float durationSec, std::vector<int16_t>& outMono, float (*fn)(float)) {
    int count = std::max(1, static_cast<int>(durationSec * kSampleRate));
    outMono.resize(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        float v = clampf(fn(t), -1.0f, 1.0f) * 28000.0f;
        outMono[i] = static_cast<int16_t>(v);
    }
}

bool PcmAudioMixer::loadWavAsset(PlatformBridge& bridge, const char* path, std::vector<int16_t>& outMono) {
    std::vector<uint8_t> raw;
    if (!bridge.readAsset(path, raw) || raw.size() < 44) return false;
    if (std::memcmp(raw.data(), "RIFF", 4) != 0 || std::memcmp(raw.data() + 8, "WAVE", 4) != 0) {
        return false;
    }

    uint16_t audioFmt = 0;
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    const uint8_t* pcmPtr = nullptr;
    uint32_t pcmBytes = 0;

    size_t pos = 12;
    while (pos + 8 <= raw.size()) {
        const uint8_t* hdr = raw.data() + pos;
        uint32_t chunkSize = readU32LE(hdr + 4);
        size_t dataStart = pos + 8;
        if (dataStart > raw.size()) break;
        uint32_t avail = static_cast<uint32_t>(std::min<size_t>(chunkSize, raw.size() - dataStart));

        if (std::memcmp(hdr, "fmt ", 4) == 0 && avail >= 16) {
            audioFmt = readU16LE(raw.data() + dataStart + 0);
            channels = readU16LE(raw.data() + dataStart + 2);
            sampleRate = readU32LE(raw.data() + dataStart + 4);
            bitsPerSample = readU16LE(raw.data() + dataStart + 14);
        } else if (std::memcmp(hdr, "data", 4) == 0) {
            pcmPtr = raw.data() + dataStart;
            pcmBytes = avail;
        }
        pos = dataStart + chunkSize + (chunkSize & 1u);
    }

    if (audioFmt != 1 || bitsPerSample != 16 || channels < 1 || sampleRate == 0 || !pcmPtr || pcmBytes < 2) {
        return false;
    }

    size_t bytesPerFrame = static_cast<size_t>(channels) * 2u;
    size_t frameCount = pcmBytes / bytesPerFrame;
    if (frameCount == 0) return false;

    std::vector<int16_t> mono(frameCount);
    for (size_t i = 0; i < frameCount; ++i) {
        int32_t sum = 0;
        for (uint16_t ch = 0; ch < channels; ++ch) {
            uint16_t u = readU16LE(pcmPtr + i * bytesPerFrame + ch * 2u);
            sum += static_cast<int16_t>(u);
        }
        mono[i] = static_cast<int16_t>(sum / static_cast<int32_t>(channels));
    }

    if (sampleRate == static_cast<uint32_t>(kSampleRate)) {
        outMono = std::move(mono);
        return true;
    }

    double ratio = static_cast<double>(sampleRate) / static_cast<double>(kSampleRate);
    size_t targetCount = std::max<size_t>(1, static_cast<size_t>(static_cast<double>(frameCount) / ratio));
    outMono.resize(targetCount);
    for (size_t i = 0; i < targetCount; ++i) {
        double src = static_cast<double>(i) * ratio;
        size_t i0 = static_cast<size_t>(src);
        size_t i1 = std::min(frameCount - 1, i0 + 1);
        double frac = src - static_cast<double>(i0);
        double s = mono[i0] * (1.0 - frac) + mono[i1] * frac;
        outMono[i] = static_cast<int16_t>(clampf(static_cast<float>(s), -32767.0f, 32767.0f));
    }
    return true;
}

void PcmAudioMixer::init(PlatformBridge& bridge) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!loadWavAsset(bridge, "sfx/button.wav", sfxButton_)) {
        synthClip(0.16f, sfxButton_, synthLaunchFn);
    }
    if (!loadWavAsset(bridge, "sfx/victory.wav", sfxVictory_)) {
        synthClip(0.52f, sfxVictory_, synthWinFn);
    }
    if (!loadWavAsset(bridge, "sfx/loselevel.wav", sfxLose_)) {
        synthClip(0.30f, sfxLose_, synthJamFn);
    }
    if (!loadWavAsset(bridge, "sfx/axolotltap.wav", sfxTap_)) {
        synthClip(0.08f, sfxTap_, synthTongueFn);
    }
    if (!loadWavAsset(bridge, "sfx/eatbloop.wav", sfxEatBloop_)) {
        synthClip(0.14f, sfxEatBloop_, synthPopFn);
    }
    synthClip(0.28f, sfxSplash_, synthSplashFn);
    synthClip(0.12f, sfxDock_, synthDockFn);

    for (auto& v : voices_) v.active = false;
}

void PcmAudioMixer::setEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    enabled_ = enabled;
    if (!enabled_) {
        for (auto& v : voices_) v.active = false;
    }
}

bool PcmAudioMixer::isEnabled() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return enabled_;
}

void PcmAudioMixer::triggerClip(const std::vector<int16_t>* clip, float gain, float pitchMultiplier) {
    if (!clip || clip->empty()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!enabled_) return;

    int targetIdx = -1;
    double maxCursor = -1.0;
    for (int i = 0; i < kMaxVoices; ++i) {
        if (!voices_[i].active) {
            targetIdx = i;
            break;
        }
        if (voices_[i].cursor > maxCursor) {
            maxCursor = voices_[i].cursor;
            targetIdx = i;
        }
    }
    if (targetIdx < 0) targetIdx = 0;

    Voice& v = voices_[targetIdx];
    v.clip = clip;
    v.cursor = 0.0;
    v.rate = clampf(pitchMultiplier, 0.25f, 4.0f);
    v.gain = gain;
    v.active = true;
}

void PcmAudioMixer::playButton() {
    triggerClip(&sfxButton_, 0.65f, 1.0f);
}

void PcmAudioMixer::playAxolotlTap() {
    triggerClip(&sfxTap_, 0.80f, 1.0f);
}

void PcmAudioMixer::playVictory() {
    triggerClip(&sfxVictory_, 0.90f, 1.0f);
}

void PcmAudioMixer::playLose() {
    triggerClip(&sfxLose_, 0.90f, 1.0f);
}

void PcmAudioMixer::playEatBloop(int step, int maxBites) {
    int clampedMax = std::max(1, maxBites);
    int clampedStep = clampVal(step, 1, clampedMax);
    double octavesGained = 1.5 * (static_cast<double>(clampedStep) / static_cast<double>(clampedMax));
    float pitch = clampf(static_cast<float>(std::pow(2.0, octavesGained)), 0.5f, 3.0f);
    triggerClip(&sfxEatBloop_, 0.85f, pitch);
}

void PcmAudioMixer::playCue(SoundCue cue, int step, int maxBites) {
    switch (cue) {
        case SoundCue::POD_LAUNCH:
        case SoundCue::UI_CLICK:
            playAxolotlTap();
            break;
        case SoundCue::TONGUE_SNAP:
        case SoundCue::VOXEL_POP:
            playEatBloop(step, maxBites);
            break;
        case SoundCue::DOCK_PARK:
            triggerClip(&sfxDock_, 0.45f, 1.0f);
            break;
        case SoundCue::DOCK_WAKE:
        case SoundCue::BOOSTER_TRIGGER:
            playButton();
            break;
        case SoundCue::HOLE_DIVE_SPLASH:
            triggerClip(&sfxSplash_, 0.70f, 1.0f);
            break;
        case SoundCue::STAGE_WIN:
            playVictory();
            break;
        case SoundCue::STAGE_JAM:
            playLose();
            break;
        default:
            playButton();
            break;
    }
}

void PcmAudioMixer::renderStereoFrames(int16_t* outInterleaved, int frameCount) {
    if (!outInterleaved || frameCount <= 0) return;

    std::lock_guard<std::mutex> lock(mutex_);
    if (!enabled_) {
        std::memset(outInterleaved, 0, static_cast<size_t>(frameCount) * 2u * sizeof(int16_t));
        return;
    }

    for (int f = 0; f < frameCount; ++f) {
        float mix = 0.0f;
        for (int vi = 0; vi < kMaxVoices; ++vi) {
            Voice& v = voices_[vi];
            if (!v.active || !v.clip || v.clip->empty()) continue;

            size_t len = v.clip->size();
            size_t i0 = static_cast<size_t>(v.cursor);
            if (i0 >= len) {
                v.active = false;
                continue;
            }
            size_t i1 = std::min(len - 1, i0 + 1);
            float frac = static_cast<float>(v.cursor - static_cast<double>(i0));
            float s = static_cast<float>((*v.clip)[i0]) * (1.0f - frac) +
                      static_cast<float>((*v.clip)[i1]) * frac;
            mix += s * v.gain;
            v.cursor += v.rate;
            if (v.cursor >= static_cast<double>(len)) {
                v.active = false;
            }
        }
        int32_t clamped = static_cast<int32_t>(clampf(mix, -32767.0f, 32767.0f));
        outInterleaved[f * 2 + 0] = static_cast<int16_t>(clamped);
        outInterleaved[f * 2 + 1] = static_cast<int16_t>(clamped);
    }
}

}  // namespace axolotl
