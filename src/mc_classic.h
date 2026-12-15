// mc_classic.h - the small LCD visuals every desktop player had, at full-screen size: bars, scope, voice print.
// SPDX-License-Identifier: MIT
#ifndef MC_CLASSIC_H
#define MC_CLASSIC_H

#include "mc_trip.h"

namespace mc {

enum ClassicLook { kGreen, kIce, kFire, kCrate, kMono, kRainbow, kDusk, kTide, kNumLooks };

struct Rgb { float r, g, b; };

inline uint32_t pack(Rgb c, float k = 1.0f)
{
    auto q = [k](float v) { return (uint32_t)std::max(0.0f, std::min(255.0f, v * k)); };
    return (q(c.r) << 16) | (q(c.g) << 8) | q(c.b);
}

// Colour at height t (0 bottom .. 1 top); x only matters for the rainbow.
inline Rgb lookColour(int look, float t, float x)
{
    static const Rgb ramp[][4] = {
        { { 22, 128, 16 }, { 48, 200, 24 }, { 224, 178, 28 }, { 236, 48, 20 } },       // green, amber, red
        { { 10, 50, 120 }, { 20, 130, 210 }, { 110, 220, 245 }, { 245, 252, 255 } },
        { { 96, 8, 4 }, { 208, 44, 8 }, { 250, 150, 20 }, { 255, 244, 170 } },
        { { 110, 16, 20 }, { 226, 38, 43 }, { 238, 170, 160 }, { 238, 236, 230 } },     // our red and bone
        { { 70, 72, 74 }, { 130, 132, 134 }, { 190, 192, 194 }, { 250, 250, 250 } },
        { { 45, 27, 72 }, { 137, 71, 133 }, { 237, 134, 128 }, { 255, 222, 163 } },
        { { 20, 39, 77 }, { 36, 108, 142 }, { 68, 198, 178 }, { 221, 248, 208 } } };
    if (look == kRainbow)
    {
        const float h = x * 5.2f; Rgb c{};
        auto w = [h](float o) { const float v = std::fabs(std::fmod(h + o, 6.0f) - 3.0f) - 1.0f; return std::max(0.0f, std::min(1.0f, v)); };
        c.r = w(0) * 255; c.g = w(4) * 255; c.b = w(2) * 255;
        const float k = 0.45f + 0.55f * t;
        return { c.r * k, c.g * k, c.b * k };
    }
    const Rgb* r = ramp[look == kDusk ? 5 : look == kTide ? 6 : std::clamp(look, 0, 4)];
    const float p = std::max(0.0f, std::min(0.9999f, t)) * 3.0f; const int i = (int)p; const float f = p - (float)i;
    return { r[i].r + (r[i + 1].r - r[i].r) * f, r[i].g + (r[i + 1].g - r[i].g) * f, r[i].b + (r[i + 1].b - r[i].b) * f };
}

class Classic
{
public:
    static constexpr int kThick = 19, kThin = 76, kPrint = 256;
    float thick[kThick] = {}, thickPeak[kThick] = {};       // also what the settings panel shows

    void update(const Analysis& au, float fs, float dt, int fall)
    {
        static const float speed[3] = { 0.7f, 1.4f, 2.8f };
        const float down = speed[std::max(0, std::min(2, fall))] * dt;
        for (int i = 0; i < kThin; ++i) step(level(au, i, kThin, fs), thin_[i], thinPeak_[i], thinV_[i], down, dt);
        for (int i = 0; i < kThick; ++i) step(level(au, i, kThick, fs), thick[i], thickPeak[i], thickV_[i], down, dt);
    }

    void bars(uint32_t* o, int w, int h, int look, bool thinBars, bool peaks) const
    {
        const int n = thinBars ? kThin : kThick, rows = 32;
        const float* v = thinBars ? thin_ : thick; const float* pk = thinBars ? thinPeak_ : thickPeak;
        std::fill(o, o + w * h, 0u);
        const int gapX = thinBars ? std::max(1, w / 480) : std::max(2, w / 160), gapY = std::max(1, h / 300);
        for (int b = 0; b < n; ++b)
        {
            const int x0 = b * w / n, x1 = (b + 1) * w / n - gapX;
            const int lit = (int)std::lround(v[b] * rows), top = std::min(rows - 1, (int)std::lround(pk[b] * rows));
            for (int r = 0; r < rows; ++r)
            {
                const float t = ((float)r + 0.5f) / rows, x = ((float)b + 0.5f) / (float)n;
                uint32_t c = 0;
                if (r < lit) c = pack(lookColour(look, t, x));
                else if (peaks && r == top && pk[b] > 0.02f) c = look == kRainbow ? pack(lookColour(look, 1, x)) : 0x00A8A8ACu;
                else c = pack(lookColour(look, t, x), 0.045f);                        // the unlit cell, barely there
                const int y1 = h - r * h / rows - gapY, y0 = h - (r + 1) * h / rows;
                for (int y = y0; y < y1; ++y) std::fill(o + y * w + x0, o + y * w + x1, c);
            }
        }
    }

    void scope(uint32_t* o, int w, int h, int look, const Analysis& au, float size) const
    {
        constexpr int cols = 160, rows = 100;               // chunky pixels, like the little window it comes from
        std::fill(o, o + w * h, 0u);
        int last = rows / 2;
        for (int i = 0; i < cols; ++i)
        {
            const int s = i * (Analysis::kWave - 1) / cols;
            const float v = 0.25f * (au.waveL[s] + au.waveR[s] + au.waveL[s + 1] + au.waveR[s + 1]) * 1.6f * size;
            const int y = std::max(0, std::min(rows - 1, (int)std::lround((0.5f - 0.5f * v) * (rows - 1))));
            if (i == 0) last = y;
            const int a = std::min(y, last + (y > last ? 1 : 0)), b = std::max(y, last - (y < last ? 1 : 0));
            for (int r = a; r <= b; ++r)
            {
                const float d = std::fabs((float)r - rows * 0.5f) / (rows * 0.5f);
                cell(o, w, h, i, r, cols, rows, pack(lookColour(look, 0.35f + 0.65f * d, (float)i / cols)));
            }
            last = y;
        }
    }

    void print(uint32_t* o, int w, int h, int look, const Analysis& au, float fs, float dt)
    {
        scroll_ += dt * 60.0f;                              // columns a second
        while (scroll_ >= 1.0f)
        {
            scroll_ -= 1.0f; head_ = (head_ + 1) % kPrint;
            for (int r = 0; r < kRows; ++r)
            {
                const float f0 = 50.0f * std::pow(300.0f, (float)r / kRows), f1 = 50.0f * std::pow(300.0f, (float)(r + 1) / kRows);
                print_[head_][r] = (uint8_t)(au.bar(f0, f1, fs) * 255.0f);
            }
        }
        uint32_t pal[256];
        for (int i = 0; i < 256; ++i) { const float t = (float)i / 255.0f; pal[i] = pack(lookColour(look == kRainbow ? (int)kFire : look, t, 0), t < 0.5f ? 2 * t * t : t); }
        for (int y = 0; y < h; ++y)
        {
            const int r = (h - 1 - y) * kRows / h;
            for (int x = 0; x < w; ++x) o[y * w + x] = pal[print_[(head_ + 1 + x * kPrint / w) % kPrint][r]];
        }
    }

private:
    static constexpr int kRows = 100;

    static float level(const Analysis& au, int i, int n, float fs)
    {
        const float a = 45.0f * std::pow(14000.0f / 45.0f, (float)i / (float)n), b = 45.0f * std::pow(14000.0f / 45.0f, (float)(i + 1) / (float)n);
        return au.bar(a, b, fs);
    }
    static void step(float now, float& v, float& pk, float& vel, float down, float dt)
    {
        v = now > v ? now : std::max(now, v - down);
        if (v >= pk) { pk = v; vel = -0.25f; }              // the little cap hangs, then falls faster and faster
        else { vel += dt * 1.1f; if (vel > 0) pk = std::max(v, pk - vel * dt * 1.6f); }
    }
    static void cell(uint32_t* o, int w, int h, int cx, int cy, int cols, int rows, uint32_t c)
    {
        const int x0 = cx * w / cols, x1 = (cx + 1) * w / cols, y0 = cy * h / rows, y1 = (cy + 1) * h / rows;
        for (int y = y0; y < y1; ++y) std::fill(o + y * w + x0, o + y * w + x1, c);
    }

    float thin_[kThin] = {}, thinPeak_[kThin] = {}, thinV_[kThin] = {}, thickV_[kThick] = {};
    uint8_t print_[kPrint][kRows] = {};
    int head_ = 0; float scroll_ = 0;
};

} // namespace mc
#endif
