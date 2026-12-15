// mc_audio.h - what the pictures know about the sound: a lock-free tap, an FFT, and bass / mid / treble followers.
//
// The audio thread only copies samples into Tap (no allocation, no locks). Everything else runs on the picture thread.
// SPDX-License-Identifier: MIT
#ifndef MC_AUDIO_H
#define MC_AUDIO_H

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace mc {

constexpr float kPi = 3.14159265358979f;

struct Tap
{
    static constexpr uint32_t kSize = 8192;                 // frames, a power of two
    float l[kSize] = {}, r[kSize] = {};
    std::atomic<uint32_t> written{ 0 };

    void push(const float* a, const float* b, int n)        // audio thread
    {
        uint32_t w = written.load(std::memory_order_relaxed);
        for (int i = 0; i < n; ++i, ++w) { l[w & (kSize - 1)] = a[i]; r[w & (kSize - 1)] = b[i]; }
        written.store(w, std::memory_order_release);
    }
    void latest(float* a, float* b, int n) const            // picture thread; a torn sample is only a pixel
    {
        uint32_t w = written.load(std::memory_order_acquire) - (uint32_t)n;
        for (int i = 0; i < n; ++i, ++w) { a[i] = l[w & (kSize - 1)]; b[i] = r[w & (kSize - 1)]; }
    }
};

class Analysis
{
public:
    static constexpr int kFft = 2048, kWave = 576, kBins = kFft / 2;

    // Smoothed waveform for drawing, -1..1 after the automatic level.
    float waveL[kWave] = {}, waveR[kWave] = {};
    float spec[kBins] = {};                                 // magnitude, 1.0 = full-scale sine
    float bass = 1, mid = 1, treb = 1, bassAtt = 1, midAtt = 1, trebAtt = 1;   // 1 = normal for this music
    float vol = 0;                                          // peak of this frame, before the automatic level
    bool  silent = true;

    Analysis()
    {
        for (int i = 0; i < kFft; ++i) win_[i] = 0.5f - 0.5f * std::cos(2.0f * kPi * (float)i / (float)kFft);
        for (int i = 0; i < kFft / 2; ++i)
        {
            twR_[i] = std::cos(2.0f * kPi * (float)i / (float)kFft);
            twI_[i] = -std::sin(2.0f * kPi * (float)i / (float)kFft);
        }
    }

    void update(const Tap& tap, float gain, float fs, float dt)
    {
        tap.latest(l_, r_, kFft);
        const uint32_t w = tap.written.load(std::memory_order_acquire);
        idle_ = (w == last_) ? idle_ + dt : 0.0f;           // the MPC stops calling an idle track: fade to silence
        last_ = w;
        const bool stalled = idle_ > 0.12f;

        float pk = 0.0f;
        for (int i = 0; i < kFft; ++i)
        {
            float a = stalled ? 0.0f : l_[i] * gain, b = stalled ? 0.0f : r_[i] * gain;
            if (!(std::fabs(a) < 100.0f)) a = 0.0f;         // also NaN
            if (!(std::fabs(b) < 100.0f)) b = 0.0f;
            l_[i] = a; r_[i] = b;
            pk = std::max(pk, std::max(std::fabs(a), std::fabs(b)));
        }
        vol = pk;
        silent = pk < 2.0e-4f;

        // Automatic level for the drawn wave: loud music is turned down fast, quiet music up slowly, silence left alone.
        if (!silent)
        {
            const float rate = pk > agc_ ? 0.2f : 1.0f - std::exp(-dt / 3.0f);
            agc_ += (std::max(pk, 0.02f) - agc_) * rate;
        }
        const float g = 0.7f / std::max(agc_, 0.02f);
        for (int i = 0; i < kWave; ++i)
        {
            waveL[i] = std::max(-1.5f, std::min(1.5f, l_[kFft - kWave + i] * g));
            waveR[i] = std::max(-1.5f, std::min(1.5f, r_[kFft - kWave + i] * g));
        }

        for (int i = 0; i < kFft; ++i) { re_[i] = 0.5f * (l_[i] + r_[i]) * win_[i]; im_[i] = 0.0f; }
        fft();
        for (int i = 0; i < kBins; ++i) spec[i] = std::sqrt(re_[i] * re_[i] + im_[i] * im_[i]) * (4.0f / (float)kFft);

        const float hz = fs / (float)kFft;
        follow(band(20, 250, hz), dt, 0, bass, bassAtt);
        follow(band(250, 2500, hz), dt, 1, mid, midAtt);
        follow(band(2500, 12000, hz), dt, 2, treb, trebAtt);
        age_ += dt;
    }

    // Level of a frequency range, 0..1 over 66 dB: what the bars show.
    float bar(float f0, float f1, float fs) const
    {
        const float hz = fs / (float)kFft;
        const float a = f0 / hz, b = std::max(f1 / hz, a + 0.5f);
        float m = 0.0f;
        for (int i = std::max(1, (int)a); i <= (int)b && i < kBins; ++i) m = std::max(m, spec[i]);
        if (b - a < 1.5f)                                   // narrower than a bin: blend, so low bars are not twins
        {
            const float c = 0.5f * (a + b); const int i = std::max(1, (int)c); const float t = c - (float)i;
            m = spec[i] + (spec[std::min(i + 1, kBins - 1)] - spec[i]) * std::max(0.0f, std::min(1.0f, t));
        }
        const float tilt = 4.5f * std::log2(std::sqrt(f0 * f1) / 1000.0f);        // music falls about this much per octave
        const float dB = 20.0f * std::log10(m + 1.0e-7f) + std::max(-18.0f, std::min(16.0f, tilt));
        return std::max(0.0f, std::min(1.0f, (dB + 62.0f) / 56.0f));
    }

private:
    float band(float f0, float f1, float hz) const
    {
        float s = 0.0f;
        for (int i = std::max(1, (int)(f0 / hz)); i < (int)(f1 / hz) && i < kBins; ++i) s += spec[i];
        return s;
    }
    void follow(float now, float dt, int k, float& rel, float& att)
    {
        const float f = dt * 30.0f;
        avg_[k] += (now - avg_[k]) * (1.0f - std::pow(now > avg_[k] ? 0.2f : 0.5f, f));
        if (!silent) lng_[k] += (now - lng_[k]) * (1.0f - std::pow(age_ < 2.0f ? 0.9f : 0.992f, f));
        const bool quiet = lng_[k] < 1.0e-4f;
        rel = quiet ? 1.0f : std::min(now / lng_[k], 6.0f);
        att = quiet ? 1.0f : std::min(avg_[k] / lng_[k], 6.0f);
        if (silent) { rel = att = 0.6f; }                   // calm, not frozen
    }
    void fft()
    {
        for (int i = 1, j = 0; i < kFft; ++i)
        {
            int bit = kFft >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(re_[i], re_[j]);           // im_ is all zero here
        }
        for (int len = 2; len <= kFft; len <<= 1)
        {
            const int h = len / 2, step = kFft / len;
            for (int i = 0; i < kFft; i += len)
                for (int k = 0; k < h; ++k)
                {
                    const float wr = twR_[k * step], wi = twI_[k * step];
                    const int a = i + k, b = a + h;
                    const float xr = re_[b] * wr - im_[b] * wi, xi = re_[b] * wi + im_[b] * wr;
                    re_[b] = re_[a] - xr; im_[b] = im_[a] - xi;
                    re_[a] += xr; im_[a] += xi;
                }
        }
    }

    float l_[kFft] = {}, r_[kFft] = {}, re_[kFft] = {}, im_[kFft] = {}, win_[kFft], twR_[kFft / 2], twI_[kFft / 2];
    float avg_[3] = {}, lng_[3] = {}, agc_ = 0.25f, age_ = 0.0f, idle_ = 0.0f;
    uint32_t last_ = 0;
};

} // namespace mc
#endif
