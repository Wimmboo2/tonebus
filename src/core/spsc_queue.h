#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace tonebus {

// Wait-free single-producer single-consumer queue (Capacity must be a power of 2).
template <typename T, size_t Capacity>
class SpscQueue {
    static_assert(Capacity >= 2 && (Capacity & (Capacity - 1)) == 0,
                  "SpscQueue Capacity must be a power of 2 >= 2");

public:
    bool push(const T& item) noexcept {
        const size_t head = head_.load(std::memory_order_relaxed);
        const size_t next = (head + 1) & kMask;
        if (next == tail_.load(std::memory_order_acquire)) {
            return false;
        }
        buffer_[head] = item;
        head_.store(next, std::memory_order_release);
        return true;
    }

    bool pop(T& out) noexcept {
        const size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire)) {
            return false;
        }
        out = buffer_[tail];
        tail_.store((tail + 1) & kMask, std::memory_order_release);
        return true;
    }

    size_t sizeApprox() const noexcept {
        const size_t h = head_.load(std::memory_order_acquire);
        const size_t t = tail_.load(std::memory_order_acquire);
        return (h - t) & kMask;
    }

    void clear() noexcept {
        tail_.store(head_.load(std::memory_order_acquire), std::memory_order_release);
    }

private:
    static constexpr size_t kMask = Capacity - 1;
    std::array<T, Capacity> buffer_{};
    alignas(64) std::atomic<size_t> head_{0};
    alignas(64) std::atomic<size_t> tail_{0};
};

// Lock-free interleaved stereo float PCM ring buffer with drift-safe linear resampling.
// Designed for Audio -> Monitor transfer when two hardware endpoints run on separate clocks.
template <size_t Frames = 32768>
class AudioRingBuffer {
    static_assert(Frames >= 512 && (Frames & (Frames - 1)) == 0,
                  "AudioRingBuffer Frames must be a power of 2 >= 512");

public:
    void reset() noexcept {
        writePos_.store(0, std::memory_order_release);
        readPos_.store(0, std::memory_order_release);
        fracPos_ = 0.0;
        lastL_ = 0.0f;
        lastR_ = 0.0f;
    }

    size_t availableFrames() const noexcept {
        const size_t w = writePos_.load(std::memory_order_acquire);
        const size_t r = readPos_.load(std::memory_order_acquire);
        return (w - r) & kMask;
    }

    // Producer (primary audio callback): overwrites nothing, drops oldest if full.
    size_t writeStereo(const float* interleaved, size_t frameCount) noexcept {
        size_t w = writePos_.load(std::memory_order_relaxed);
        const size_t r = readPos_.load(std::memory_order_acquire);
        const size_t avail = (w - r) & kMask;
        const size_t freeFrames = kMask - avail;
        const size_t toWrite = std::min(frameCount, freeFrames);

        for (size_t i = 0; i < toWrite; ++i) {
            const size_t idx = ((w + i) & kMask) * 2;
            data_[idx] = interleaved[i * 2];
            data_[idx + 1] = interleaved[i * 2 + 1];
        }
        writePos_.store((w + toWrite) & kMask, std::memory_order_release);
        return toWrite;
    }

    // Consumer (monitor callback): adaptive linear resampling tracks clock drift smoothly.
    void readStereoDriftSafe(float* outInterleaved,
                             size_t frameCount,
                             size_t targetFillFrames = 1024) noexcept {
        const size_t w = writePos_.load(std::memory_order_acquire);
        size_t r = readPos_.load(std::memory_order_relaxed);
        size_t avail = (w - r) & kMask;

        // Hard recovery on gross overrun/underrun (e.g. device sleep/resume).
        if (avail > targetFillFrames * 6) {
            r = (w - targetFillFrames) & kMask;
            fracPos_ = 0.0;
            avail = targetFillFrames;
        }
        if (avail < 2) {
            for (size_t i = 0; i < frameCount; ++i) {
                lastL_ *= 0.992f;
                lastR_ *= 0.992f;
                outInterleaved[i * 2] = lastL_;
                outInterleaved[i * 2 + 1] = lastR_;
            }
            readPos_.store(r, std::memory_order_release);
            return;
        }

        // Gentle proportional rate nudge in [0.997, 1.003] to eliminate slow clock drift.
        const double err = static_cast<double>(static_cast<int64_t>(avail) - static_cast<int64_t>(targetFillFrames));
        const double normErr = std::clamp(err / std::max(1.0, static_cast<double>(targetFillFrames) * 2.0), -1.0, 1.0);
        const double step = 1.0 + normErr * 0.003;

        for (size_t i = 0; i < frameCount; ++i) {
            const size_t curAvail = (w - r) & kMask;
            if (curAvail < 2) {
                lastL_ *= 0.992f;
                lastR_ *= 0.992f;
                outInterleaved[i * 2] = lastL_;
                outInterleaved[i * 2 + 1] = lastR_;
                continue;
            }

            const size_t i0 = (r & kMask) * 2;
            const size_t i1 = ((r + 1) & kMask) * 2;
            const float f = static_cast<float>(fracPos_);
            const float l = data_[i0] + (data_[i1] - data_[i0]) * f;
            const float rr = data_[i0 + 1] + (data_[i1 + 1] - data_[i0 + 1]) * f;
            outInterleaved[i * 2] = l;
            outInterleaved[i * 2 + 1] = rr;
            lastL_ = l;
            lastR_ = rr;

            fracPos_ += step;
            while (fracPos_ >= 1.0) {
                fracPos_ -= 1.0;
                r = (r + 1) & kMask;
            }
        }
        readPos_.store(r, std::memory_order_release);
    }

private:
    static constexpr size_t kMask = Frames - 1;
    std::array<float, Frames * 2> data_{};
    alignas(64) std::atomic<size_t> writePos_{0};
    alignas(64) std::atomic<size_t> readPos_{0};
    double fracPos_ = 0.0;
    float lastL_ = 0.0f;
    float lastR_ = 0.0f;
};

}  // namespace tonebus
