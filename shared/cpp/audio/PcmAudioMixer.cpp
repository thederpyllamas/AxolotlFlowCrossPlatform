#include "PcmAudioMixer.hpp"
#include "../math/Math3D.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace axolotl {
namespace {

constexpr double kPiAudio = 3.14159265358979323846;

constexpr double kTwoPiAudio = 2.0 * kPiAudio;

template <typename SampleFn>
void generateMonoClip(float durationSec, std::vector<int16_t>& outMono, SampleFn&& fn) {
    const int count = std::max(1, static_cast<int>(durationSec * static_cast<float>(PcmAudioMixer::kSampleRate)));
    outMono.resize(static_cast<size_t>(count));
    const float dt = 1.0f / static_cast<float>(PcmAudioMixer::kSampleRate);
    for (int i = 0; i < count; ++i) {
        float t = static_cast<float>(i) * dt;
        float v = clampf(fn(t, dt), -1.0f, 1.0f) * 28000.0f;
        outMono[static_cast<size_t>(i)] = static_cast<int16_t>(v);
    }
}

// Smooth attack/release envelope helper to prevent clicks at boundaries.
inline float smoothAttack(float t, float attackSec) {
    if (attackSec <= 0.0f || t >= attackSec) return 1.0f;
    float x = clampf(t / attackSec, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// Crisp modern UI click (~45ms): tight pitch drop + subtle second harmonic + soft transient.
void buildButtonClickClip(std::vector<int16_t>& outMono) {
    double phase = 0.0;
    generateMonoClip(0.046f, outMono, [&](float t, float dt) {
        float p = clampf(t / 0.046f, 0.0f, 1.0f);
        float freq = 960.0f - 580.0f * (1.0f - std::exp(-t * 95.0f));
        phase += kTwoPiAudio * static_cast<double>(freq) * static_cast<double>(dt);
        float env = smoothAttack(t, 0.002f) * std::exp(-t * 88.0f) * (1.0f - p * p * p);
        float tone = std::sin(static_cast<float>(phase)) * 0.80f +
                     std::sin(static_cast<float>(phase * 2.0)) * 0.18f;
        return tone * env;
    });
}

// Cute aquatic chirp/pop when tapping an axolotl (~95ms).
void buildAxolotlTapClip(std::vector<int16_t>& outMono) {
    double phase = 0.0;
    generateMonoClip(0.095f, outMono, [&](float t, float dt) {
        float p = clampf(t / 0.095f, 0.0f, 1.0f);
        // Quick friendly upward bubble bend that settles gently
        float freq = 440.0f + 380.0f * std::sin(p * 2.15f);
        phase += kTwoPiAudio * static_cast<double>(freq) * static_cast<double>(dt);
        float env = smoothAttack(t, 0.004f) * std::exp(-t * 26.0f) * (1.0f - p * p);
        float s1 = std::sin(static_cast<float>(phase));
        float s2 = std::sin(static_cast<float>(phase * 2.0)) * 0.14f;
        return (s1 + s2) * 0.82f * env;
    });
}

// Soft organic water-drop/bubble bloop when eating a voxel (~125ms), lowered one octave.
// Scaled upward in pitch per bite by playEatBloop(step, maxBites).
void buildEatBloopClip(std::vector<int16_t>& outMono) {
    double phase = 0.0;
    generateMonoClip(0.125f, outMono, [&](float t, float dt) {
        float p = clampf(t / 0.125f, 0.0f, 1.0f);
        // Classic liquid droplet upward sweep
        float freq = 0.5f * (290.0f + 490.0f * (1.0f - std::exp(-t * 28.0f)));
        phase += kTwoPiAudio * static_cast<double>(freq) * static_cast<double>(dt);
        float env = smoothAttack(t, 0.005f) * std::exp(-t * 23.0f) * (1.0f - p * p);
        float s1 = std::sin(static_cast<float>(phase));
        float s2 = std::sin(static_cast<float>(phase * 2.0)) * 0.10f;
        return (s1 + s2) * 0.85f * env;
    });
}

// Cute playful double-bubble splash when diving into the hole (~220ms).
void buildHoleDiveClip(std::vector<int16_t>& outMono) {
    double phaseA = 0.0;
    double phaseB = 0.0;
    uint32_t rng = 0x5A17D1E5u;
    float lpNoise = 0.0f;
    generateMonoClip(0.22f, outMono, [&](float t, float dt) {
        // Primary upward dive bloop
        float freqA = 330.0f + 540.0f * (1.0f - std::exp(-t * 22.0f));
        phaseA += kTwoPiAudio * static_cast<double>(freqA) * static_cast<double>(dt);
        float envA = smoothAttack(t, 0.005f) * std::exp(-t * 17.0f);
        float popA = std::sin(static_cast<float>(phaseA)) * envA * 0.72f;

        // Secondary cute high bubble pop at t >= 0.065s
        float popB = 0.0f;
        if (t >= 0.065f) {
            float tb = t - 0.065f;
            float pb = clampf(tb / 0.155f, 0.0f, 1.0f);
            float freqB = 560.0f + 560.0f * (1.0f - std::exp(-tb * 28.0f));
            phaseB += kTwoPiAudio * static_cast<double>(freqB) * static_cast<double>(dt);
            float envB = smoothAttack(tb, 0.004f) * std::exp(-tb * 22.0f) * (1.0f - pb * pb);
            popB = std::sin(static_cast<float>(phaseB)) * envB * 0.62f;
        }

        // Soft low-passed water shimmer
        rng = rng * 1664525u + 1013904223u;
        float white = (static_cast<float>(static_cast<int32_t>(rng >> 8) & 0xFFFF) / 32768.0f) - 1.0f;
        lpNoise = lpNoise * 0.84f + white * 0.16f;
        float splashEnv = smoothAttack(t, 0.010f) * std::exp(-t * 14.0f) * clampf(1.0f - t / 0.22f, 0.0f, 1.0f);
        return (popA + popB + lpNoise * splashEnv * 0.22f) * 0.90f;
    });
}

// Gentle soft drop when docking in a holding tray slot (~100ms).
void buildDockClip(std::vector<int16_t>& outMono) {
    double phase = 0.0;
    generateMonoClip(0.10f, outMono, [&](float t, float dt) {
        float p = clampf(t / 0.10f, 0.0f, 1.0f);
        float freq = 390.0f - 140.0f * (1.0f - std::exp(-t * 24.0f));
        phase += kTwoPiAudio * static_cast<double>(freq) * static_cast<double>(dt);
        float env = smoothAttack(t, 0.004f) * std::exp(-t * 25.0f) * (1.0f - p * p);
        return std::sin(static_cast<float>(phase)) * 0.65f * env;
    });
}

// Cool organic victory marimba/chime arpeggio (~620ms): C5 -> E5 -> G5 -> C6.
void buildVictoryClip(std::vector<int16_t>& outMono) {
    static constexpr float kNotes[4] = {523.25f, 659.25f, 783.99f, 1046.50f};
    static constexpr float kStarts[4] = {0.00f, 0.09f, 0.18f, 0.27f};
    double phases[4] = {0.0, 0.0, 0.0, 0.0};
    generateMonoClip(0.62f, outMono, [&](float t, float dt) {
        float sum = 0.0f;
        for (int n = 0; n < 4; ++n) {
            if (t < kStarts[n]) continue;
            float lt = t - kStarts[n];
            float remain = clampf((0.62f - t) / 0.06f, 0.0f, 1.0f);
            phases[n] += kTwoPiAudio * static_cast<double>(kNotes[n]) * static_cast<double>(dt);
            float decayRate = (n == 3) ? 6.5f : 9.5f;
            float env = smoothAttack(lt, 0.004f) * std::exp(-lt * decayRate) * remain;
            float osc = std::sin(static_cast<float>(phases[n])) * 0.78f +
                        std::sin(static_cast<float>(phases[n] * 2.0)) * 0.18f +
                        std::sin(static_cast<float>(phases[n] * 3.0)) * 0.05f;
            sum += osc * env * (n == 3 ? 0.55f : 0.42f);
        }
        return sum;
    });
}

// Soft organic descending two-tone level failed sound (~440ms).
void buildLoseClip(std::vector<int16_t>& outMono) {
    double phase1 = 0.0;
    double phase2 = 0.0;
    generateMonoClip(0.44f, outMono, [&](float t, float dt) {
        float out = 0.0f;
        if (t < 0.24f) {
            float p1 = clampf(t / 0.24f, 0.0f, 1.0f);
            float freq1 = 392.0f - 82.0f * p1;
            phase1 += kTwoPiAudio * static_cast<double>(freq1) * static_cast<double>(dt);
            float env1 = smoothAttack(t, 0.008f) * std::exp(-t * 10.5f) * (1.0f - p1 * p1);
            out += (std::sin(static_cast<float>(phase1)) * 0.80f +
                    std::sin(static_cast<float>(phase1 * 2.0)) * 0.15f) * env1 * 0.65f;
        }
        if (t >= 0.15f) {
            float t2 = t - 0.15f;
            float p2 = clampf(t2 / 0.29f, 0.0f, 1.0f);
            float freq2 = 293.66f - 108.0f * p2;
            phase2 += kTwoPiAudio * static_cast<double>(freq2) * static_cast<double>(dt);
            float env2 = smoothAttack(t2, 0.008f) * std::exp(-t2 * 7.5f) * (1.0f - p2 * p2);
            out += (std::sin(static_cast<float>(phase2)) * 0.82f +
                    std::sin(static_cast<float>(phase2 * 2.0)) * 0.12f) * env2 * 0.72f;
        }
        return out;
    });
}

}  // namespace

void PcmAudioMixer::init(PlatformBridge& bridge) {
    (void)bridge;
    std::lock_guard<std::mutex> lock(mutex_);
    buildButtonClickClip(sfxButton_);
    buildVictoryClip(sfxVictory_);
    buildLoseClip(sfxLose_);
    buildAxolotlTapClip(sfxTap_);
    buildEatBloopClip(sfxEatBloop_);
    buildHoleDiveClip(sfxSplash_);
    buildDockClip(sfxDock_);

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
    triggerClip(&sfxButton_, 0.68f, 1.0f);
}

void PcmAudioMixer::playAxolotlTap() {
    triggerClip(&sfxTap_, 0.78f, 1.0f);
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
            triggerClip(&sfxDock_, 0.40f, 1.25f);
            break;
        case SoundCue::UI_CLICK:
            playButton();
            break;
        case SoundCue::TONGUE_SNAP:
        case SoundCue::VOXEL_POP:
            playEatBloop(step, maxBites);
            break;
        case SoundCue::DOCK_PARK:
            triggerClip(&sfxDock_, 0.50f, 1.0f);
            break;
        case SoundCue::DOCK_WAKE:
        case SoundCue::BOOSTER_TRIGGER:
            playButton();
            break;
        case SoundCue::HOLE_DIVE_SPLASH:
            triggerClip(&sfxSplash_, 0.82f, 1.0f);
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
