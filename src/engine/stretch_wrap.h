#pragma once

#include <memory>
#include <vector>

namespace tonebus {

// Low-latency real-time mono pitch + formant shifter wrapping Signalsmith Stretch.
// Always compile stretch_wrap.cpp with -O2 so FFT loops stay glitch-free.
class StretchWrap {
public:
    StretchWrap();
    ~StretchWrap();

    StretchWrap(const StretchWrap&) = delete;
    StretchWrap& operator=(const StretchWrap&) = delete;

    // Allocates all internal FFT and scratch buffers. Call off the audio thread.
    void prepare(float sampleRate, int maxBlockFrames = 2048);
    void reset();

    // Zero-allocation audio-thread processing (inMono -> outMono).
    void process(const float* inMono,
                 float* outMono,
                 int frames,
                 float semitones,
                 float formantPercent,
                 float mix01);

    int inputLatency() const;
    int outputLatency() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    float sampleRate_ = 48000.0f;
    int maxFrames_ = 2048;
    std::vector<float> wetBuf_;
    float lastSemitones_ = 0.0f;
    float lastFormant_ = 0.0f;
};

}  // namespace tonebus
