#include "dsp_chain.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace tonebus {

namespace {

inline float dbToLin(float db) noexcept {
    return std::pow(10.0f, db / 20.0f);
}

inline float sanitize(float x) noexcept {
    return std::isfinite(x) ? x : 0.0f;
}

constexpr double kTwoPi = 6.28318530717958647692;

// Classic Freeverb delay lengths scaled to arbitrary sample rate (44.1 kHz baseline).
constexpr int kCombL[4] = {1116, 1277, 1422, 1557};
constexpr int kCombR[4] = {1139, 1300, 1445, 1580};
constexpr int kApL[2]   = {556, 441};
constexpr int kApR[2]   = {579, 464};

}  // namespace

DspChain::DspChain() = default;

void DspChain::prepare(float sampleRate, int maxBlockFrames) {
    sampleRate_ = std::max(8000.0f, sampleRate);
    maxFrames_ = std::max(64, maxBlockFrames);

    dryBuf_.assign(static_cast<size_t>(maxFrames_), 0.0f);
    workBuf_.assign(static_cast<size_t>(maxFrames_), 0.0f);

    stretch_.prepare(sampleRate_, maxFrames_);

    const float scale = sampleRate_ / 44100.0f;
    for (size_t i = 0; i < 4; ++i) {
        combL_[i].init(static_cast<size_t>(std::max(16.0f, kCombL[i] * scale)));
        combR_[i].init(static_cast<size_t>(std::max(16.0f, kCombR[i] * scale)));
    }
    for (size_t i = 0; i < 2; ++i) {
        apL_[i].init(static_cast<size_t>(std::max(16.0f, kApL[i] * scale)));
        apR_[i].init(static_cast<size_t>(std::max(16.0f, kApR[i] * scale)));
    }

    reset();
}

void DspChain::reset() {
    gateEnv_ = 0.0f;
    gateGain_ = 1.0f;
    gateOpen_ = true;
    stretch_.reset();
    eqLowState_.reset();
    eqMidState_.reset();
    eqHighState_.reset();
    modPhase_ = 0.0;
    radioBp1_.reset();
    radioBp2_.reset();
    crushHold_ = 0.0f;
    crushAccum_ = 0.0f;
    for (auto& c : combL_) c.clear();
    for (auto& c : combR_) c.clear();
    for (auto& a : apL_) a.clear();
    for (auto& a : apR_) a.clear();
    smoothMute_ = 1.0f;
    smoothBypass_ = 1.0f;
    smoothGain_ = 0.8f;
    smoothDryWet_ = 1.0f;
    wasPitchEnabled_ = false;
    wasReverbEnabled_ = false;
}

void DspChain::process(const float* inMono,
                       float* outStereo,
                       int frames,
                       const FxParams& params,
                       bool voiceChangerEnabled,
                       bool micMuted) {
    if (!inMono || !outStereo || frames <= 0) return;

    const float sr = sampleRate_;
    const float ramp5ms = 1.0f / std::max(1.0f, sr * 0.005f);

    // Precompute per-block filter coefficients (zero allocations).
    const eq::BiquadCoeffs loC = params.eqEnabled ? eq::makeLowShelf(sr, 120.0f, params.eqLowDb, 0.707f) : eq::BiquadCoeffs{};
    const eq::BiquadCoeffs miC = params.eqEnabled ? eq::makePeaking(sr, 1200.0f, params.eqMidDb, 1.0f) : eq::BiquadCoeffs{};
    const eq::BiquadCoeffs hiC = params.eqEnabled ? eq::makeHighShelf(sr, 6000.0f, params.eqHighDb, 0.707f) : eq::BiquadCoeffs{};
    const eq::BiquadCoeffs bpC = eq::makeBandpass(sr, 1350.0f, 1.05f);

    const float thrLin = dbToLin(params.gateThresholdDb);
    const float floorLin = dbToLin(params.gateReductionDb);
    const float gateAtt = 1.0f - std::exp(-1.0f / std::max(1.0f, sr * 0.004f));
    const float gateRel = 1.0f - std::exp(-1.0f / std::max(1.0f, sr * (std::max(20.0f, params.gateReleaseMs) * 0.001f)));
    const float envAtt = 1.0f - std::exp(-1.0f / std::max(1.0f, sr * 0.003f));
    const float envRel = 1.0f - std::exp(-1.0f / std::max(1.0f, sr * 0.045f));

    const float drive01 = std::clamp(params.drive / 100.0f, 0.0f, 1.0f);
    const float driveAmt = 1.0f + drive01 * 7.5f;
    const float bpMix = std::clamp(params.radioBandpass / 100.0f, 0.0f, 1.0f);
    const float crush01 = std::clamp(params.bitcrush / 100.0f, 0.0f, 1.0f);
    const float carrierHz = (params.robotCarrierHz >= 1.0f) ? std::clamp(params.robotCarrierHz, 1.0f, 240.0f) : 0.0f;
    const double modInc = (carrierHz > 0.0f) ? (kTwoPi * static_cast<double>(carrierHz) / static_cast<double>(sr)) : 0.0;
    const float srFactor = (crush01 > 0.01f) ? (1.0f / (1.0f + crush01 * 12.0f)) : 1.0f;
    const float bitLevels = (crush01 > 0.01f) ? std::pow(2.0f, 16.0f - crush01 * 12.0f) : 0.0f;

    const float revRoom = 0.68f + std::clamp(params.reverbSize / 100.0f, 0.0f, 1.0f) * 0.27f;
    const float revDamp = 0.12f + std::clamp(params.reverbDamp / 100.0f, 0.0f, 1.0f) * 0.65f;
    const float revMix = params.reverbEnabled ? std::clamp(params.reverbMix / 100.0f, 0.0f, 1.0f) : 0.0f;

    const float targetMute = micMuted ? 0.0f : 1.0f;
    const float targetBypass = voiceChangerEnabled ? 1.0f : 0.0f;
    const float targetGain = std::clamp(params.voiceVolume / 100.0f, 0.0f, 1.5f);
    const float targetDW = std::clamp(params.masterDryWet / 100.0f, 0.0f, 1.0f);

    // Clear stale STFT / delay tails cleanly whenever Pitch or Reverb transitions OFF -> ON.
    if (params.pitchEnabled && !wasPitchEnabled_) {
        stretch_.reset();
    }
    wasPitchEnabled_ = params.pitchEnabled;

    if (params.reverbEnabled && !wasReverbEnabled_) {
        for (auto& c : combL_) c.clear();
        for (auto& c : combR_) c.clear();
        for (auto& a : apL_) a.clear();
        for (auto& a : apR_) a.clear();
    }
    wasReverbEnabled_ = params.reverbEnabled;

    int offset = 0;
    while (offset < frames) {
        const int chunk = std::min(frames - offset, maxFrames_);

        // 0. Save clean dry signal + apply Stage 1 (Noise Gate)
        for (int i = 0; i < chunk; ++i) {
            const float x = sanitize(inMono[offset + i]);
            dryBuf_[i] = x;

            float g = x;
            if (params.gateEnabled) {
                const float ax = std::fabs(x);
                gateEnv_ += (ax - gateEnv_) * (ax > gateEnv_ ? envAtt : envRel);
                const bool wantOpen = gateOpen_ ? (gateEnv_ > thrLin * 0.72f) : (gateEnv_ > thrLin);
                gateOpen_ = wantOpen;
                const float targetG = wantOpen ? 1.0f : floorLin;
                gateGain_ += (targetG - gateGain_) * (targetG > gateGain_ ? gateAtt : gateRel);
                g = x * gateGain_;
            } else {
                gateOpen_ = true;
                gateGain_ = 1.0f;
            }
            workBuf_[i] = g;
        }

        // 2. Stage 2: Pitch & Formant (Signalsmith Stretch)
        if (params.pitchEnabled) {
            stretch_.process(workBuf_.data(), workBuf_.data(), chunk,
                             params.pitchSemitones, params.formantShift, params.pitchMix / 100.0f);
        }

        // 3–5 + Master Stage sample loop
        for (int i = 0; i < chunk; ++i) {
            float s = sanitize(workBuf_[i]);

            // Stage 3: 3-Band EQ
            if (params.eqEnabled) {
                s = eqLowState_.process(s, loC);
                s = eqMidState_.process(s, miC);
                s = eqHighState_.process(s, hiC);
            }

            // Stage 4: Robot / Radio
            if (params.modEnabled) {
                if (drive01 > 0.005f) {
                    const float norm = 1.0f / std::tanh(driveAmt);
                    s = std::tanh(s * driveAmt) * norm;
                }
                if (carrierHz > 0.0f) {
                    const float mod = static_cast<float>(std::sin(modPhase_));
                    modPhase_ += modInc;
                    if (modPhase_ >= kTwoPi) modPhase_ -= kTwoPi;
                    s *= mod;
                }
                if (bpMix > 0.005f) {
                    float bp = radioBp1_.process(s, bpC);
                    bp = radioBp2_.process(bp, bpC) * 1.35f;
                    s = s + (bp - s) * bpMix;
                }
                if (crush01 > 0.01f) {
                    crushAccum_ += srFactor;
                    if (crushAccum_ >= 1.0f) {
                        crushAccum_ -= 1.0f;
                        float q = s;
                        if (bitLevels > 2.0f) {
                            q = std::round(s * bitLevels) / bitLevels;
                        }
                        crushHold_ = q;
                    }
                    s = s + (crushHold_ - s) * crush01;
                }
            }

            // Stage 5: Stereo Reverb (zero-alloc Schroeder/Freeverb)
            float wetL = s;
            float wetR = s;
            if (revMix > 0.001f) {
                const float rIn = s * 0.018f;
                float sumL = 0.0f;
                float sumR = 0.0f;
                for (size_t c = 0; c < 4; ++c) {
                    sumL += combL_[c].process(rIn, revDamp, revRoom);
                    sumR += combR_[c].process(rIn, revDamp, revRoom);
                }
                for (size_t a = 0; a < 2; ++a) {
                    sumL = apL_[a].process(sumL);
                    sumR = apR_[a].process(sumR);
                }
                wetL = s * (1.0f - revMix * 0.35f) + sumL * (revMix * 2.2f);
                wetR = s * (1.0f - revMix * 0.35f) + sumR * (revMix * 2.2f);
            }

            // Master smooth ramps (anti-click on mute / bypass / slider moves)
            smoothMute_ += (targetMute - smoothMute_) * ramp5ms;
            smoothBypass_ += (targetBypass - smoothBypass_) * ramp5ms;
            smoothGain_ += (targetGain - smoothGain_) * ramp5ms;
            smoothDryWet_ += (targetDW - smoothDryWet_) * ramp5ms;

            const float dry = dryBuf_[i];
            const float fxL = dry + (wetL - dry) * smoothDryWet_;
            const float fxR = dry + (wetR - dry) * smoothDryWet_;

            // Bypassed dry mic runs at unity 1.0x gain instead of inheriting preset Voice Volume attenuation.
            const float effGain = 1.0f + (smoothGain_ - 1.0f) * smoothBypass_;
            const float outL = (dry + (fxL - dry) * smoothBypass_) * effGain * smoothMute_;
            const float outR = (dry + (fxR - dry) * smoothBypass_) * effGain * smoothMute_;

            const int oi = (offset + i) * 2;
            outStereo[oi] = sanitize(outL);
            outStereo[oi + 1] = sanitize(outR);
        }

        offset += chunk;
    }
}

void DspChain::applySoftLimiter(float* interleavedStereo, int frames) noexcept {
    if (!interleavedStereo || frames <= 0) return;
    // -0.5 dBFS ceiling ≈ 0.94406f
    constexpr float kCeiling = 0.94406f;
    constexpr float kKnee = 0.72f;
    constexpr float kSpan = kCeiling - kKnee;
    constexpr float kInvSpan = 1.0f / kSpan;

    const int n = frames * 2;
    for (int i = 0; i < n; ++i) {
        float x = interleavedStereo[i];
        if (!std::isfinite(x)) {
            interleavedStereo[i] = 0.0f;
            continue;
        }
        const float ax = std::fabs(x);
        if (ax > kKnee) {
            const float sign = (x >= 0.0f) ? 1.0f : -1.0f;
            const float excess = (ax - kKnee) * kInvSpan;
            x = sign * (kKnee + kSpan * std::tanh(excess));
        }
        interleavedStereo[i] = x;
    }
}

}  // namespace tonebus
