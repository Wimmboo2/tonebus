#include "stretch_wrap.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <signalsmith-stretch.h>

namespace tonebus {

struct StretchWrap::Impl {
    signalsmith::stretch::SignalsmithStretch<float> stretch;
};

StretchWrap::StretchWrap() : impl_(std::make_unique<Impl>()) {}
StretchWrap::~StretchWrap() = default;

void StretchWrap::prepare(float sampleRate, int maxBlockFrames) {
    sampleRate_ = std::max(8000.0f, sampleRate);
    maxFrames_ = std::max(64, maxBlockFrames);
    wetBuf_.assign(static_cast<size_t>(maxFrames_), 0.0f);
    // Low-latency preset tuned for real-time speech.
    impl_->stretch.presetCheaper(1, sampleRate_);
    impl_->stretch.reset();
    lastSemitones_ = 0.0f;
    lastFormant_ = 0.0f;
}

void StretchWrap::reset() {
    if (impl_) impl_->stretch.reset();
    std::fill(wetBuf_.begin(), wetBuf_.end(), 0.0f);
    lastSemitones_ = 0.0f;
    lastFormant_ = 0.0f;
}

int StretchWrap::inputLatency() const {
    return impl_ ? impl_->stretch.inputLatency() : 0;
}

int StretchWrap::outputLatency() const {
    return impl_ ? impl_->stretch.outputLatency() : 0;
}

void StretchWrap::process(const float* inMono,
                          float* outMono,
                          int frames,
                          float semitones,
                          float formantPercent,
                          float mix01) {
    if (!inMono || !outMono || frames <= 0) return;
    const float mix = std::clamp(mix01, 0.0f, 1.0f);
    const bool neutral = (std::fabs(semitones) < 0.02f && std::fabs(formantPercent) < 0.5f);
    if (!impl_ || mix < 0.001f || neutral) {
        if (inMono != outMono) {
            std::memcpy(outMono, inMono, static_cast<size_t>(frames) * sizeof(float));
        }
        return;
    }

    const float formantSemi = std::clamp(formantPercent * 0.12f, -12.0f, 12.0f);
    if (std::fabs(semitones - lastSemitones_) > 0.005f || std::fabs(formantSemi - lastFormant_) > 0.01f) {
        const float tonalityLimit = std::min(0.45f, 8000.0f / sampleRate_);
        impl_->stretch.setTransposeSemitones(std::clamp(semitones, -12.0f, 12.0f), tonalityLimit);
        impl_->stretch.setFormantSemitones(formantSemi, true);
        lastSemitones_ = semitones;
        lastFormant_ = formantSemi;
    }

    // Process in chunks <= maxFrames_ to strictly avoid heap allocations.
    int offset = 0;
    while (offset < frames) {
        const int chunk = std::min(frames - offset, maxFrames_);
        const float* inPtr = inMono + offset;
        const float* inChans[1] = {inPtr};
        float* outChans[1] = {wetBuf_.data()};

        impl_->stretch.process(inChans, chunk, outChans, chunk);

        for (int i = 0; i < chunk; ++i) {
            float w = wetBuf_[i];
            if (!std::isfinite(w)) w = 0.0f;
            const float d = inPtr[i];
            outMono[offset + i] = d + (w - d) * mix;
        }
        offset += chunk;
    }
}

}  // namespace tonebus
