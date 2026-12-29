#pragma once

#include <algorithm>
#include <cmath>
#include <complex>

namespace tonebus::eq {

constexpr double kPi = 3.14159265358979323846;

struct BiquadCoeffs {
    float b0 = 1.0f;
    float b1 = 0.0f;
    float b2 = 0.0f;
    float a1 = 0.0f;
    float a2 = 0.0f;
};

struct BiquadState {
    float z1 = 0.0f;
    float z2 = 0.0f;

    void reset() noexcept { z1 = 0.0f; z2 = 0.0f; }

    inline float process(float x, const BiquadCoeffs& c) noexcept {
        const float y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        // Flush tiny denormals
        if (std::fabs(z1) < 1e-20f) z1 = 0.0f;
        if (std::fabs(z2) < 1e-20f) z2 = 0.0f;
        return y;
    }
};

inline BiquadCoeffs makeLowShelf(float sampleRate, float freqHz, float gainDb, float slopeQ = 0.707f) noexcept {
    if (std::fabs(gainDb) < 0.05f) return {};
    const double sr = std::max(8000.0, static_cast<double>(sampleRate));
    const double f0 = std::clamp(static_cast<double>(freqHz), 20.0, sr * 0.45);
    const double A = std::pow(10.0, static_cast<double>(gainDb) / 40.0);
    const double w0 = 2.0 * kPi * f0 / sr;
    const double cs = std::cos(w0);
    const double sn = std::sin(w0);
    const double alpha = sn / (2.0 * std::max(0.1, static_cast<double>(slopeQ)));
    const double sq = 2.0 * std::sqrt(A) * alpha;

    const double b0 = A * ((A + 1.0) - (A - 1.0) * cs + sq);
    const double b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cs);
    const double b2 = A * ((A + 1.0) - (A - 1.0) * cs - sq);
    const double a0 = (A + 1.0) + (A - 1.0) * cs + sq;
    const double a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cs);
    const double a2 = (A + 1.0) + (A - 1.0) * cs - sq;
    const double inv = 1.0 / a0;
    return {
        static_cast<float>(b0 * inv),
        static_cast<float>(b1 * inv),
        static_cast<float>(b2 * inv),
        static_cast<float>(a1 * inv),
        static_cast<float>(a2 * inv)
    };
}

inline BiquadCoeffs makePeaking(float sampleRate, float freqHz, float gainDb, float q = 1.0f) noexcept {
    if (std::fabs(gainDb) < 0.05f) return {};
    const double sr = std::max(8000.0, static_cast<double>(sampleRate));
    const double f0 = std::clamp(static_cast<double>(freqHz), 20.0, sr * 0.45);
    const double A = std::pow(10.0, static_cast<double>(gainDb) / 40.0);
    const double w0 = 2.0 * kPi * f0 / sr;
    const double cs = std::cos(w0);
    const double sn = std::sin(w0);
    const double alpha = sn / (2.0 * std::max(0.1, static_cast<double>(q)));

    const double b0 = 1.0 + alpha * A;
    const double b1 = -2.0 * cs;
    const double b2 = 1.0 - alpha * A;
    const double a0 = 1.0 + alpha / A;
    const double a1 = -2.0 * cs;
    const double a2 = 1.0 - alpha / A;
    const double inv = 1.0 / a0;
    return {
        static_cast<float>(b0 * inv),
        static_cast<float>(b1 * inv),
        static_cast<float>(b2 * inv),
        static_cast<float>(a1 * inv),
        static_cast<float>(a2 * inv)
    };
}

inline BiquadCoeffs makeHighShelf(float sampleRate, float freqHz, float gainDb, float slopeQ = 0.707f) noexcept {
    if (std::fabs(gainDb) < 0.05f) return {};
    const double sr = std::max(8000.0, static_cast<double>(sampleRate));
    const double f0 = std::clamp(static_cast<double>(freqHz), 20.0, sr * 0.45);
    const double A = std::pow(10.0, static_cast<double>(gainDb) / 40.0);
    const double w0 = 2.0 * kPi * f0 / sr;
    const double cs = std::cos(w0);
    const double sn = std::sin(w0);
    const double alpha = sn / (2.0 * std::max(0.1, static_cast<double>(slopeQ)));
    const double sq = 2.0 * std::sqrt(A) * alpha;

    const double b0 = A * ((A + 1.0) + (A - 1.0) * cs + sq);
    const double b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cs);
    const double b2 = A * ((A + 1.0) + (A - 1.0) * cs - sq);
    const double a0 = (A + 1.0) - (A - 1.0) * cs + sq;
    const double a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cs);
    const double a2 = (A + 1.0) - (A - 1.0) * cs - sq;
    const double inv = 1.0 / a0;
    return {
        static_cast<float>(b0 * inv),
        static_cast<float>(b1 * inv),
        static_cast<float>(b2 * inv),
        static_cast<float>(a1 * inv),
        static_cast<float>(a2 * inv)
    };
}

inline BiquadCoeffs makeBandpass(float sampleRate, float freqHz, float q = 1.2f) noexcept {
    const double sr = std::max(8000.0, static_cast<double>(sampleRate));
    const double f0 = std::clamp(static_cast<double>(freqHz), 60.0, sr * 0.45);
    const double w0 = 2.0 * kPi * f0 / sr;
    const double cs = std::cos(w0);
    const double sn = std::sin(w0);
    const double alpha = sn / (2.0 * std::max(0.1, static_cast<double>(q)));

    const double b0 = alpha;
    const double b1 = 0.0;
    const double b2 = -alpha;
    const double a0 = 1.0 + alpha;
    const double a1 = -2.0 * cs;
    const double a2 = 1.0 - alpha;
    const double inv = 1.0 / a0;
    return {
        static_cast<float>(b0 * inv),
        static_cast<float>(b1 * inv),
        static_cast<float>(b2 * inv),
        static_cast<float>(a1 * inv),
        static_cast<float>(a2 * inv)
    };
}

inline float magnitudeResponse(const BiquadCoeffs& c, float freqHz, float sampleRate) noexcept {
    const double w = 2.0 * kPi * static_cast<double>(freqHz) / std::max(8000.0, static_cast<double>(sampleRate));
    const std::complex<double> z1(std::cos(w), -std::sin(w));
    const std::complex<double> z2 = z1 * z1;
    const std::complex<double> num = static_cast<double>(c.b0) + static_cast<double>(c.b1) * z1 + static_cast<double>(c.b2) * z2;
    const std::complex<double> den = 1.0 + static_cast<double>(c.a1) * z1 + static_cast<double>(c.a2) * z2;
    const double d = std::abs(den);
    return (d < 1e-12) ? 1.0f : static_cast<float>(std::abs(num) / d);
}

// Exact combined magnitude response in dB for tonebus's 3-band EQ (120 Hz / 1.2 kHz / 6 kHz).
inline float chainMagnitudeDb(float freqHz, float sampleRate, float lowDb, float midDb, float highDb) noexcept {
    const BiquadCoeffs lo = makeLowShelf(sampleRate, 120.0f, lowDb, 0.707f);
    const BiquadCoeffs mi = makePeaking(sampleRate, 1200.0f, midDb, 1.0f);
    const BiquadCoeffs hi = makeHighShelf(sampleRate, 6000.0f, highDb, 0.707f);
    const float mag = magnitudeResponse(lo, freqHz, sampleRate)
                    * magnitudeResponse(mi, freqHz, sampleRate)
                    * magnitudeResponse(hi, freqHz, sampleRate);
    return 20.0f * std::log10(std::max(1e-4f, mag));
}

}  // namespace tonebus::eq
