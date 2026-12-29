#pragma once

#include <array>
#include <vector>
#include "../core/contracts.h"
#include "../core/eq_math.h"
#include "stretch_wrap.h"

namespace tonebus {

// Zero-allocation real-time 5-stage voice FX processor + transparent soft limiter.
// Signal chain: Noise Gate -> Pitch/Formant -> 3-Band EQ -> Robot/Radio -> Stereo Reverb -> Master Dry/Wet & Gain.
class DspChain {
public:
    DspChain();

    // Allocates all scratch and delay buffers. Call off the audio thread.
    void prepare(float sampleRate, int maxBlockFrames = 2048);
    void reset();

    // Zero-allocation mono -> interleaved stereo processing.
    void process(const float* inMono,
                 float* outStereo,
                 int frames,
                 const FxParams& params,
                 bool voiceChangerEnabled,
                 bool micMuted);

    // Transparent soft-knee tanh ceiling limiter at -0.5 dBFS (~0.944f).
    // Apply after summing voice + soundboard clips.
    static void applySoftLimiter(float* interleavedStereo, int frames) noexcept;

    bool gateOpen() const noexcept { return gateOpen_; }

private:
    struct CombFilter {
        std::vector<float> buf;
        size_t idx = 0;
        float filterStore = 0.0f;

        void init(size_t size) { buf.assign(size, 0.0f); idx = 0; filterStore = 0.0f; }
        void clear() { std::fill(buf.begin(), buf.end(), 0.0f); idx = 0; filterStore = 0.0f; }
        inline float process(float x, float damp, float feedback) noexcept {
            const float out = buf[idx];
            filterStore = out * (1.0f - damp) + filterStore * damp;
            if (std::fabs(filterStore) < 1e-20f) filterStore = 0.0f;
            buf[idx] = x + filterStore * feedback;
            if (++idx >= buf.size()) idx = 0;
            return out;
        }
    };

    struct AllpassFilter {
        std::vector<float> buf;
        size_t idx = 0;

        void init(size_t size) { buf.assign(size, 0.0f); idx = 0; }
        void clear() { std::fill(buf.begin(), buf.end(), 0.0f); idx = 0; }
        inline float process(float x) noexcept {
            const float b = buf[idx];
            const float out = -x + b;
            buf[idx] = x + b * 0.5f;
            if (std::fabs(buf[idx]) < 1e-20f) buf[idx] = 0.0f;
            if (++idx >= buf.size()) idx = 0;
            return out;
        }
    };

    float sampleRate_ = 48000.0f;
    int maxFrames_ = 2048;

    // Pre-allocated scratch buffers
    std::vector<float> dryBuf_;
    std::vector<float> workBuf_;

    // Stage 1: Noise Gate state
    float gateEnv_ = 0.0f;
    float gateGain_ = 1.0f;
    bool gateOpen_ = true;

    // Stage 2: Signalsmith pitch/formant shifter
    StretchWrap stretch_;

    // Stage 3: 3-Band EQ biquad state
    eq::BiquadState eqLowState_;
    eq::BiquadState eqMidState_;
    eq::BiquadState eqHighState_;

    // Stage 4: Robot / Radio state
    double modPhase_ = 0.0;
    eq::BiquadState radioBp1_;
    eq::BiquadState radioBp2_;
    float crushHold_ = 0.0f;
    float crushAccum_ = 0.0f;

    // Stage 5: Stereo Freeverb/Schroeder network (4 combs + 2 allpasses per channel)
    std::array<CombFilter, 4> combL_;
    std::array<CombFilter, 4> combR_;
    std::array<AllpassFilter, 2> apL_;
    std::array<AllpassFilter, 2> apR_;

    // Master anti-click smoothing
    float smoothMute_ = 1.0f;
    float smoothBypass_ = 1.0f;
    float smoothGain_ = 0.8f;
    float smoothDryWet_ = 1.0f;
    bool wasPitchEnabled_ = false;
    bool wasReverbEnabled_ = false;
};

}  // namespace tonebus
