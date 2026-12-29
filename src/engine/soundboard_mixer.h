#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include "../core/contracts.h"
#include "clip_loader.h"

namespace tonebus {

// Fixed 16-slot polyphonic soundboard mixer.
// ZERO heap allocations and ZERO mutexes inside mix().
class SoundboardMixer {
public:
    static constexpr size_t kMaxVoices = 16;
    static constexpr size_t kMaxTrackedClips = 128;

    void prepare(float sampleRate) noexcept;
    void reset() noexcept;

    // Trigger/stop commands executed strictly on the audio thread.
    // The caller guarantees `clipData` stays alive until retired well after all voices finish.
    void trigger(int clipSlot,
                 const DecodedClip* clipData,
                 ClipPlayMode mode,
                 float gain) noexcept;

    void stopClip(int clipSlot) noexcept;
    void stopAll() noexcept;
    void setClipGain(int clipSlot, float gain) noexcept;

    // Adds active voices into interleaved stereo output buffer (accumulates +=).
    void mixAdd(float* interleavedStereo, int frames) noexcept;

    // Lock-free UI progress telemetry.
    bool isClipPlaying(int clipSlot) const noexcept;
    float clipProgress(int clipSlot) const noexcept;
    int activeVoiceCount() const noexcept;

private:
    struct Voice {
        bool active = false;
        bool fadingOut = false;
        int clipSlot = -1;
        const DecodedClip* data = nullptr;
        size_t pos = 0;
        float gain = 1.0f;
        float fade = 1.0f;
        float fadeStep = 0.0f;
        uint64_t age = 0;
    };

    void beginFadeOut(Voice& v) noexcept;
    void refreshTelemetry() noexcept;

    float sampleRate_ = 48000.0f;
    float fadeSamples_ = 240.0f;  // 5 ms anti-click fade-out
    uint64_t seq_ = 1;
    std::array<Voice, kMaxVoices> voices_{};
    std::array<std::atomic<uint8_t>, kMaxTrackedClips> clipPlaying_{};
    std::array<std::atomic<float>, kMaxTrackedClips> clipProgress_{};
};

}  // namespace tonebus
