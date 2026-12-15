// mc_show.h - six more full-screen pictures, written here. Each one is a kind of display people had
// beside a music player around 2000, redrawn for this plugin. No other player's code.
//
//   Ring    a round spectrum with the wave drawn inside it
//   Stars   points rushing out of the middle
//   City    towers of the spectrum, receding down a street
//   Flame   heat rising off the spectrum
//   Figure  left against right, with a phosphor trail (a lag opens it into a loop)
//   Dots    a grid of lamps, one column per band
//   Halo    a rose of the spectrum, folded around the middle
//   Plasma  three moving waves, pushed by the bass
//   Rain    drops, one column per band, faster when that band is loud
//   Coil    a helix of the wave, coming toward you
//   Bloom   soft lamps orbiting, each one a band
//   Warp    scan lines shoved sideways by the wave
//
// Colour comes from the same Look ramp as the bars. Speed, Motion, Trails and Wave season the motion.
// Colour and Light do what they say. Mirror repeats Stars and Figure. Pixels only: no allocation.
// SPDX-License-Identifier: MIT
#ifndef MC_SHOW_H
#define MC_SHOW_H

#include "mc_classic.h"

namespace mc {

struct ShowKnobs
{
    int look = 0, mirror = 0, fall = 1;
    bool thin = false, peaks = true;
    float speed = 1, motion = 1, trails = 0, wave = 1, colour = 1, light = 1;
    float dt = 1.0f / 30.0f, fs = 44100.0f;
};

class Show
{
public:
    Show()
    {
        for (int i = 0; i < 256; ++i) sin_[i] = std::sin(2.0f * kPi * (float)i / 256.0f);
    }

    void reset()
    {
        std::memset(heat_, 0, sizeof heat_);
        std::memset(city_, 0, sizeof city_);
        std::memset(ringV_, 0, sizeof ringV_);
        std::memset(ringPk_, 0, sizeof ringPk_);
        std::memset(ringVel_, 0, sizeof ringVel_);
        starsReady_ = false; rainReady_ = false; cityHead_ = 0; cityAcc_ = 0; burst_ = 0; bassHot_ = false;
    }

    void ring(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k)
    {
        std::fill(o, o + w * h, 0u);
        spin_ += k.dt * (0.04f + 0.16f * k.motion) * std::max(0.25f, k.speed);
        float band[kBands];
        levels(au, k.fs, band, kBands);
        const float down = (k.fall == 0 ? 0.7f : k.fall == 2 ? 2.8f : 1.4f) * k.dt;
        for (int i = 0; i < kBands; ++i) follow(band[i], ringV_[i], ringPk_[i], ringVel_[i], down, k.dt);

        const float cx = w * 0.5f, cy = h * 0.5f, rad = std::min(cx, cy);
        const float rIn = rad * 0.36f, rOut = rad * (0.80f + 0.08f * std::min(k.wave, 1.4f));
        const float slot = 2.0f * kPi / kBands;
        const float half = slot * (k.thin ? 0.22f : 0.42f);
        const uint32_t dim = tone(lookColour(k.look, 0.2f, 0.5f), k, 0.10f);
        const uint32_t bezel = tone(lookColour(k.look, 0.55f, 0.5f), k, 0.28f);
        const int x0 = std::max(0, (int)(cx - rOut - 1)), x1 = std::min(w, (int)(cx + rOut + 2));
        const int y0 = std::max(0, (int)(cy - rOut - 1)), y1 = std::min(h, (int)(cy + rOut + 2));
        for (int y = y0; y < y1; ++y)
        {
            const float dy = (float)y - cy;
            for (int x = x0; x < x1; ++x)
            {
                const float dx = (float)x - cx, r = std::sqrt(dx * dx + dy * dy);
                if (r < rIn || r > rOut) continue;
                float ang = std::atan2(dy, dx) - spin_;
                ang -= std::floor(ang / (2.0f * kPi)) * 2.0f * kPi;
                const int i = std::min(kBands - 1, (int)(ang / slot));
                float da = std::fabs(ang - (i + 0.5f) * slot);
                const bool rim = r < rIn + 2.0f || r > rOut - 2.0f;
                if (da > half) { o[y * w + x] = rim ? bezel : dim; continue; }
                const float litR = rIn + (rOut - rIn) * ringV_[i];
                const float pkR = rIn + (rOut - rIn) * ringPk_[i];
                if (k.peaks && ringPk_[i] > 0.04f && std::fabs(r - pkR) < 2.2f)
                    o[y * w + x] = k.look == kRainbow ? tone(lookColour(k.look, 1, (float)i / kBands), k, 1) : 0x00D2D2D2u;
                else if (r <= litR)
                    o[y * w + x] = tone(lookColour(k.look, 0.22f + 0.78f * (r - rIn) / (rOut - rIn), (float)i / kBands), k, 1.0f);
                else
                    o[y * w + x] = rim ? bezel : dim;
            }
        }
        loop(o, w, h, au, k, cx, cy, rIn * 0.62f, rIn * 0.16f);
        const float pulse = 5.0f + 8.0f * std::min(1.0f, au.bass * 0.45f);
        disc(o, w, h, cx, cy, pulse, tone(lookColour(k.look, 0.9f, 0.15f), k, 0.55f + 0.45f * std::min(1.0f, au.bass * 0.5f)));
    }

    void stars(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k)
    {
        if (!starsReady_)
        {
            for (int i = 0; i < kStars; ++i) respawn(star_[i], true);
            starsReady_ = true;
        }
        const int keep = std::max(80, std::min(250, (int)(196 + k.trails * 48) - (au.silent ? 40 : 0)));
        fade(o, w * h, keep);
        const bool hit = au.bassAtt > 1.45f && !bassHot_;
        bassHot_ = au.bassAtt > 1.25f;
        if (hit) burst_ = 28;
        const float kick = std::max(0.0f, std::min(2.0f, au.bassAtt - 0.8f));
        const float step = (0.55f + 0.85f * kick) * std::max(0.25f, k.speed) * k.dt;
        const float turn = spin_ + k.dt * k.motion * 0.35f;
        spin_ = turn;
        const float c = std::cos(turn), s = std::sin(turn);
        const float cx = w * 0.5f, cy = h * 0.5f;
        const int copies = k.mirror <= 0 ? 1 : k.mirror == 1 ? 2 : k.mirror == 2 ? 4 : 6;
        float cs[6], sn[6];
        for (int n = 0; n < copies; ++n)
        {
            const float a = (float)n * 2.0f * kPi / (float)copies;
            cs[n] = std::cos(a); sn[n] = std::sin(a);
        }
        const float spread = 0.42f * std::min(cx, cy) * (0.85f + 0.2f * std::min(k.wave, 1.5f));
        for (int i = 0; i < kStars; ++i)
        {
            Star& st = star_[i];
            st.z -= step * (0.65f + 0.7f * st.z);
            if (st.z < 0.04f) respawn(st, false);
            const float x = st.x * c - st.y * s, y = st.x * s + st.y * c;
            const float p = spread / st.z;
            const float bright = (1.0f - st.z) * (0.45f + 0.55f * std::min(1.0f, au.mid));
            Rgb col = lookColour(k.look, 0.3f + 0.7f * (1.0f - st.z), st.tint);
            if (st.z < 0.22f)
            {
                const float w = (0.22f - st.z) / 0.22f;
                col.r += (255.0f - col.r) * w; col.g += (255.0f - col.g) * w; col.b += (255.0f - col.b) * w;
            }
            const uint32_t pix = tone(col, k, 0.35f + bright);
            const int sz = st.z < 0.16f ? 3 : 2;
            for (int n = 0; n < copies; ++n)
            {
                const float xr = x * cs[n] - y * sn[n], yr = x * sn[n] + y * cs[n];
                stamp(o, w, h, (int)(cx + xr * p), (int)(cy + yr * p), sz, pix);
            }
        }
        disc(o, w, h, cx, cy, 3.0f + au.bass * 4.0f, tone(lookColour(k.look, 0.9f, 0.5f), k, 0.85f));
    }

    void city(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k)
    {
        float band[kCityX];
        levels(au, k.fs, band, kCityX);
        cityAcc_ += k.dt * (3.5f + 6.0f * std::max(0.0f, k.speed - 0.25f));
        while (cityAcc_ >= 1.0f && cityAcc_ < 8.0f)
        {
            cityAcc_ -= 1.0f;
            float* row = city_[cityHead_];
            for (int i = 0; i < kCityX; ++i) row[i] = band[i];
            cityHead_ = (cityHead_ + 1) % kCityZ;
        }
        if (cityAcc_ >= 8.0f) cityAcc_ = 0;

        const int hy = (int)(h * 0.40f);
        for (int y = 0; y < h; ++y)
        {
            const float t = y < hy ? (float)y / (float)std::max(1, hy) : 1.0f;
            const float ground = y < hy ? 0.0f : (float)(y - hy) / (float)std::max(1, h - hy);
            const uint32_t sky = tone(lookColour(k.look, 0.15f + 0.2f * t, 0.5f), k, y < hy ? 0.04f + 0.06f * t : 0.03f + 0.05f * ground);
            std::fill(o + y * w, o + y * w + w, sky);
            if (y > hy)
            {
                const int half = (int)(w * (0.015f + 0.20f * ground));
                const int x0 = std::max(0, w / 2 - half), x1 = std::min(w, w / 2 + half);
                const uint32_t road = tone(lookColour(k.look, 0.08f, 0.5f), k, 0.09f);
                std::fill(o + y * w + x0, o + y * w + x1, road);
            }
        }

        const float down = (k.fall == 0 ? 0.7f : k.fall == 2 ? 2.8f : 1.4f) * k.dt;
        for (int i = 0; i < kCityX; ++i) follow(band[i], cityV_[i], cityPk_[i], cityVel_[i], down, k.dt);
        // A street: towers on the left, towers on the right, the road empty in the middle.
        // Far rows sit on the horizon and are short; the near row is wider and taller, but never tall enough to hide the rest.
        for (int z = kCityZ - 1; z >= 0; --z)
        {
            const float d = (float)z / (float)(kCityZ - 1);             // 0 nearest
            const float front = 1.0f - d;
            const float floorY = hy + (h - hy) * 0.92f * std::pow(front, 1.35f);
            const float reach = h * 0.22f * (0.28f + 0.72f * front) * std::max(0.2f, k.wave);
            const float gap = w * (0.04f + 0.18f * front);
            const float outer = w * (0.50f - 0.46f * (0.22f + 0.78f * front));
            const int src = (cityHead_ - 1 - z + kCityZ * 8) % kCityZ;
            const float* row = z == 0 ? cityV_ : city_[src];
            const float shade = 0.22f + 0.78f * (0.35f + 0.65f * front);
            auto side = [&](int i0, int i1, float xL, float xR)
            {
                const int n = i1 - i0;
                for (int i = i0; i < i1; ++i)
                {
                    const float lv = std::max(0.0f, std::min(1.0f, row[i]));
                    const float u = (float)(i - i0) / (float)n;
                    int a = (int)(xL + (xR - xL) * u), b = (int)(xL + (xR - xL) * (u + 1.0f / n)) - 1;
                    a = std::max(0, a); b = std::min(w, b);
                    if (b <= a) continue;
                    const int y1 = std::min(h - 1, (int)floorY);
                    const int y0 = std::max(0, y1 - (int)(lv * reach));
                    const uint32_t face = tone(lookColour(k.look, 0.18f + 0.82f * lv, (float)i / kCityX), k, shade);
                    for (int y = y0; y < y1; ++y) std::fill(o + y * w + a, o + y * w + b, face);
                    const uint32_t edge = tone(lookColour(k.look, 0.1f + 0.4f * lv, (float)i / kCityX), k, shade * 0.55f);
                    const int s0 = std::max(a, b - std::max(1, (b - a) / 5));
                    for (int y = y0; y < y1; ++y) std::fill(o + y * w + s0, o + y * w + b, edge);
                    if (k.peaks && z == 0 && cityPk_[i] > 0.06f && y0 > 0 && y0 < h)
                        std::fill(o + (y0 - 1) * w + a, o + (y0 - 1) * w + b, 0x00E0E0E0u);
                }
            };
            side(0, kCityX / 2 - 1, outer, w * 0.5f - gap * 0.5f);
            side(kCityX / 2 + 1, kCityX, w * 0.5f + gap * 0.5f, w - outer);
        }
    }

    void flame(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k)
    {
        float band[kFW];
        levels(au, k.fs, band, kFW);
        const int loss = std::max(1, std::min(6, (int)(2.4f - k.trails * 1.5f)));
        const float hot = (0.75f + 0.25f * std::min(k.speed, 2.0f)) * (0.65f + 0.4f * std::min(1.5f, au.bass));
        for (int x = 0; x < kFW; ++x)
        {
            const uint32_t n = (uint32_t)(x * 374761393u + frame_ * 668265263u);
            const int nz = (int)(((n ^ (n >> 13)) * 1274126177u) >> 24);
            const int v = (int)(band[x] * 255.0f * hot) + (nz & 31);
            heat_[kFH - 1][x] = (uint8_t)std::min(255, v);
        }
        for (int y = kFH - 2; y >= 0; --y)
            for (int x = 0; x < kFW; ++x)
            {
                const int xm = x == 0 ? 0 : x - 1, xp = x + 1 == kFW ? x : x + 1;
                const int y2 = std::min(kFH - 1, y + 2);
                int s = (heat_[y + 1][xm] + heat_[y + 1][x] + heat_[y + 1][xp] + heat_[y2][x]) / 4 - loss;
                if (((x * 17 + y * 131 + (int)frame_) & 3) == 0) s -= 1;
                heat_[y][x] = (uint8_t)std::max(0, s);
            }
        ++frame_;
        for (int y = 0; y < h; ++y)
        {
            const int gy = std::min(kFH - 1, y * kFH / h);
            for (int x = 0; x < w; ++x)
            {
                const int gx = std::min(kFW - 1, x * kFW / w);
                const int v = heat_[gy][gx];
                if (v < 8) { o[y * w + x] = 0; continue; }
                const float t = (float)(v - 8) / 247.0f;
                o[y * w + x] = tone(lookColour(k.look, 0.15f + 0.85f * t, (float)gx / kFW), k, 0.35f + 0.65f * t);
            }
        }
    }

    void figure(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k)
    {
        const int keep = std::max(60, std::min(230, (int)(128 + k.trails * 55) - (au.silent ? 30 : 0)));
        fade(o, w * h, keep);
        const float cx = w * 0.5f, cy = h * 0.5f, rad = std::min(cx, cy) * 0.86f;
        const uint32_t glass = tone(lookColour(k.look, 0.4f, 0.5f), k, 0.16f);
        bezel(o, w, h, cx, cy, rad, glass);
        for (int x = 0; x < w; ++x) glow(o, w, h, x, (int)cy, glass);
        for (int y = 0; y < h; ++y) glow(o, w, h, (int)cx, y, glass);

        const float ang = time_;
        time_ += k.dt * (0.4f + 1.4f * k.motion) * std::max(0.25f, k.speed);
        const float c = std::cos(ang), s = std::sin(ang);
        const int lag = 6 + (int)(std::max(0.0f, k.motion) * 90.0f);
        const float amp = std::min(cx, cy) * 0.72f * std::max(0.25f, k.wave);
        const uint32_t col = tone(lookColour(k.look, 0.75f, 0.3f), k, 1.0f);
        const int copies = k.mirror <= 0 ? 1 : k.mirror == 1 ? 2 : k.mirror == 2 ? 4 : 6;
        float cs[6], sn[6];
        for (int n = 0; n < copies; ++n)
        {
            const float a = (float)n * 2.0f * kPi / (float)copies;
            cs[n] = std::cos(a); sn[n] = std::sin(a);
        }
        const int N = 480;
        int px[6], py[6];
        for (int n = 0; n < copies; ++n) px[n] = py[n] = -1;
        for (int i = 0; i < N; ++i)
        {
            const int s0 = i * (Analysis::kWave - 1) / N;
            const int s1 = (s0 + lag) % Analysis::kWave;
            const float x = au.waveL[s0];
            const float y = 0.65f * au.waveR[s1] + 0.35f * au.waveL[s1];
            const float xr = x * c - y * s, yr = x * s + y * c;
            for (int n = 0; n < copies; ++n)
            {
                const int ix = (int)(cx + (xr * cs[n] - yr * sn[n]) * amp);
                const int iy = (int)(cy - (xr * sn[n] + yr * cs[n]) * amp);
                if (px[n] >= 0) stroke(o, w, h, px[n], py[n], ix, iy, col, false);
                px[n] = ix; py[n] = iy;
            }
        }
    }

    void dots(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k)
    {
        const int keep = std::max(60, std::min(240, (int)(150 + k.trails * 70)));
        fade(o, w * h, keep);
        float band[kDotsX];
        levels(au, k.fs, band, kDotsX);
        time_ += k.dt * (0.6f + 0.8f * std::max(0.0f, k.speed));
        constexpr int cols = kDotsX, rows = 18;
        const float wob = 0.45f * k.motion;
        for (int j = 0; j < rows; ++j)
            for (int i = 0; i < cols; ++i)
            {
                const float u = (float)i / (cols - 1), v = (float)j / (rows - 1);
                const float b = band[i];
                const float ox = sn(time_ * 1.7f + v * 9.0f) * wob;
                const float oy = sn(time_ * 1.3f + u * 8.0f + 1.7f) * wob;
                const float gx = (i + 0.5f + ox) / cols, gy = (j + 0.5f + oy) / rows;
                const int x0 = (int)(gx * w), y0 = (int)(gy * h);
                const int cw = std::max(2, (int)(w / cols * (k.thin ? 0.28f : 0.55f)));
                const int ch = std::max(2, (int)(h / rows * (k.thin ? 0.28f : 0.55f)));
                const float t = 0.25f + 0.75f * (0.5f + 0.5f * sn(time_ * 2.2f * k.speed + u * 6.0f + v * 4.0f));
                const uint32_t col = tone(lookColour(k.look, t * (0.35f + 0.65f * b), u), k, 0.18f + 0.82f * b * std::max(0.25f, k.wave));
                fill(o, w, h, x0 - cw / 2, y0 - ch / 2, cw, ch, col);
            }
    }

    void halo(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k)
    {
        const int keep = std::max(70, std::min(230, (int)(140 + k.trails * 60)));
        fade(o, w * h, keep);
        time_ += k.dt * (0.35f + 1.1f * k.speed) * std::max(0.2f, k.motion + 0.2f);
        float band[24];
        levels(au, k.fs, band, 24);
        const float cx = w * 0.5f, cy = h * 0.5f, rad = std::min(cx, cy) * 0.86f * std::max(0.35f, k.wave);
        const int copies = k.mirror <= 0 ? 1 : k.mirror == 1 ? 2 : k.mirror == 2 ? 4 : 6;
        const int N = 220;
        int px[6], py[6];
        for (int n = 0; n < copies; ++n) px[n] = py[n] = -1;
        for (int i = 0; i <= N; ++i)
        {
            const float u = (float)(i % N) / (float)N;
            const float a = u * 2.0f * kPi * 3.0f + time_;
            const float b = band[(i * 24 / N) % 24];
            const float rose = 0.28f + 0.72f * (0.55f + 0.45f * sn(a * 5.0f)) * (0.35f + 0.65f * b);
            const float rr = rad * rose;
            for (int n = 0; n < copies; ++n)
            {
                const float rot = a + (float)n * 2.0f * kPi / (float)copies;
                const int x = (int)(cx + std::cos(rot) * rr), y = (int)(cy + std::sin(rot) * rr);
                const uint32_t col = tone(lookColour(k.look, 0.35f + 0.65f * b, u), k, 0.45f + 0.55f * b);
                if (px[n] >= 0) stroke(o, w, h, px[n], py[n], x, y, col, !k.thin);
                px[n] = x; py[n] = y;
            }
        }
    }

    void plasma(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k)
    {
        time_ += k.dt * (0.55f + 1.6f * std::max(0.2f, k.speed));
        const float push = std::min(2.2f, au.bass) * 1.4f;
        const float sx = (0.045f + 0.04f * k.motion) * (k.thin ? 1.7f : 1.0f);
        const float sy = 0.07f + 0.03f * std::max(0.2f, k.wave);
        const float t0 = time_, t1 = time_ * 0.73f, t2 = time_ * 1.15f + push;
        // The preview and full screen sample the same field. Cache the colour grading and the
        // horizontal wave once per frame so that deeper palettes cost little on the MPC.
        uint32_t palette[256];
        for (int i = 0; i < 256; ++i)
        {
            const float u = (float)i / 255.0f;
            palette[i] = tone(lookColour(k.look, u, 0), k, 0.22f + 0.78f*u);
        }
        const float dx = 480.0f / w, dy = 300.0f / h;
        plasmaX_.resize(w);
        for (int x = 0; x < w; ++x) plasmaX_[x] = sn(x * dx * sx + t0);
        for (int y = 0; y < h; ++y)
        {
            const float fy = y * dy, rowWave = sn(fy * sy - t1);
            uint32_t* row = o + y * w;
            for (int x = 0; x < w; ++x)
            {
                const float v = plasmaX_[x] + rowWave + sn((x * dx + fy) * sx * 0.55f + t2);
                const float u = std::clamp(0.5f + v * 0.22f, 0.0f, 1.0f);
                row[x] = k.look == kRainbow
                    ? tone(lookColour(kRainbow, u, (float)x / w), k, 0.22f + 0.78f * u)
                    : palette[(int)(u * 255.0f + 0.5f)];
            }
        }
    }

    void rain(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k)
    {
        if (!rainReady_)
        {
            for (int i = 0; i < kDrops; ++i) { drop_[i].x = (rnd() % 1000) * 0.001f; drop_[i].y = (rnd() % 1000) * 0.001f; drop_[i].v = 0.15f; drop_[i].hue = (rnd() % 1000) * 0.001f; }
            rainReady_ = true;
        }
        const int keep = std::max(50, std::min(220, (int)(100 + k.trails * 80)));
        fade(o, w * h, keep);
        float band[16];
        levels(au, k.fs, band, 16);
        const float fast = (0.35f + 0.9f * std::max(0.2f, k.speed)) * k.dt;
        const int sz = k.thin ? 2 : 3;
        for (int i = 0; i < kDrops; ++i)
        {
            Drop& d = drop_[i];
            const int bi = std::clamp((int)(d.x * 16.0f), 0, 15);
            d.y += fast * (0.35f + 1.4f * d.v) * (0.45f + band[bi]);
            d.x += sn(time_ + d.hue * 9.0f) * k.motion * k.dt * 0.04f;
            if (d.y > 1.05f || d.x < -0.05f || d.x > 1.05f)
            {
                d.y = -0.02f; d.x = (rnd() % 1000) * 0.001f; d.v = 0.25f + band[bi]; d.hue = (float)bi / 16.0f;
            }
            const uint32_t col = tone(lookColour(k.look, 0.4f + 0.6f * band[bi], d.hue), k, 0.35f + 0.65f * band[bi] * std::max(0.3f, k.wave));
            stamp(o, w, h, (int)(d.x * w), (int)(d.y * h), sz, col);
        }
        time_ += k.dt;
    }

    void coil(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k)
    {
        const int keep = std::max(60, std::min(230, (int)(120 + k.trails * 70)));
        fade(o, w * h, keep);
        time_ += k.dt * (0.7f + 1.8f * std::max(0.2f, k.speed));
        const float cx = w * 0.5f, rad = std::min(w, h) * 0.42f * std::max(0.3f, k.wave);
        const int N = 200;
        int px = -1, py = -1;
        for (int i = 0; i <= N; ++i)
        {
            const float u = (float)i / (float)N;
            const int s = std::min(Analysis::kWave - 1, (int)(u * (Analysis::kWave - 1)));
            const float wv = 0.5f * (au.waveL[s] + au.waveR[s]);
            const float front = 1.0f - u;
            const float a = time_ * (1.2f + k.motion) + u * 18.0f;
            const float rr = rad * (0.15f + 0.85f * front) * (1.0f + 0.35f * wv);
            const int x = (int)(cx + std::cos(a) * rr);
            const int y = (int)(u * (h - 1));
            const uint32_t col = tone(lookColour(k.look, 0.3f + 0.7f * front, u), k, 0.3f + 0.7f * (0.4f + 0.6f * std::fabs(wv)));
            if (i) stroke(o, w, h, px, py, x, y, col, !k.thin && front > 0.45f);
            px = x; py = y;
        }
    }

    void bloom(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k)
    {
        const int keep = std::max(70, std::min(235, (int)(150 + k.trails * 55)));
        fade(o, w * h, keep);
        time_ += k.dt * (0.25f + 0.9f * std::max(0.2f, k.speed));
        float band[8];
        levels(au, k.fs, band, 8);
        const float cx = w * 0.5f, cy = h * 0.5f, orbit = std::min(cx, cy) * (0.28f + 0.22f * k.motion);
        for (int i = 0; i < 8; ++i)
        {
            const float a = time_ * (0.6f + 0.15f * i) + (float)i * 2.0f * kPi / 8.0f;
            const float rad = std::min(cx, cy) * (0.06f + 0.22f * band[i]) * std::max(0.35f, k.wave);
            const float x = cx + std::cos(a) * orbit * (0.55f + 0.45f * band[i]);
            const float y = cy + std::sin(a * 0.85f + 0.4f) * orbit * 0.72f;
            const uint32_t col = tone(lookColour(k.look, 0.45f + 0.55f * band[i], (float)i / 8.0f), k, 0.25f + 0.75f * band[i]);
            disc(o, w, h, x, y, std::max(2.0f, rad), col);
            disc(o, w, h, x, y, std::max(1.0f, rad * 0.45f), tone(lookColour(k.look, 0.9f, (float)i / 8.0f), k, 0.5f + 0.5f * band[i]));
        }
    }

    void warp(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k)
    {
        std::fill(o, o + w * h, 0u);
        time_ += k.dt * (0.6f + 2.0f * std::max(0.2f, k.speed));
        float band[32];
        levels(au, k.fs, band, 32);
        const int step = k.thin ? 3 : 2;
        for (int y = 0; y < h; y += step)
        {
            const float u = (float)y / (float)std::max(1, h);
            const int s = std::min(Analysis::kWave - 1, (int)(u * (Analysis::kWave - 1)));
            const float wv = 0.5f * (au.waveL[s] + au.waveR[s]);
            const int bi = std::min(31, (int)(u * 32.0f));
            const int shift = (int)(wv * w * 0.22f * k.wave + sn(u * 14.0f + time_ * 2.0f) * 12.0f * k.motion);
            const uint32_t col = tone(lookColour(k.look, 0.3f + 0.7f * band[bi], u), k, 0.2f + 0.8f * std::max(band[bi], std::fabs(wv)));
            const int x1 = w / 2 + shift;
            const int half = (int)(w * (0.18f + 0.28f * std::max(0.2f, k.wave)));
            for (int x = std::max(0, x1 - half); x < std::min(w, x1 + half); x += 2) glow(o, w, h, x, y, col);
        }
    }

private:
    static constexpr int kBands = 64, kStars = 480, kCityX = 24, kCityZ = 14, kFW = 96, kFH = 60, kDotsX = 32, kDrops = 220;

    std::vector<float> plasmaX_;

    struct Star { float x, y, z, tint; };
    struct Drop { float x, y, v, hue; };

    static uint32_t tone(Rgb c, const ShowKnobs& k, float gain)
    {
        const float y = 0.30f * c.r + 0.59f * c.g + 0.11f * c.b;
        const float s = k.colour;
        c.r = y + (c.r - y) * s; c.g = y + (c.g - y) * s; c.b = y + (c.b - y) * s;
        return pack(c, gain * k.light);
    }
    static void levels(const Analysis& au, float fs, float* o, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float a = 40.0f * std::pow(400.0f, (float)i / (float)n);
            const float b = 40.0f * std::pow(400.0f, (float)(i + 1) / (float)n);
            o[i] = au.bar(a, b, fs);
        }
    }
    static void follow(float now, float& v, float& pk, float& vel, float down, float dt)
    {
        v = now > v ? now : std::max(now, v - down);
        if (v >= pk) { pk = v; vel = -0.25f; }
        else { vel += dt * 1.1f; if (vel > 0) pk = std::max(v, pk - vel * dt * 1.6f); }
    }
    static void fade(uint32_t* o, int n, int keep)
    {
        for (int i = 0; i < n; ++i)
        {
            const uint32_t c = o[i];
            o[i] = ((((c >> 16) & 255) * keep >> 8) << 16) | ((((c >> 8) & 255) * keep >> 8) << 8) | ((c & 255) * keep >> 8);
        }
    }
    static void glow(uint32_t* o, int w, int h, int x, int y, uint32_t c)
    {
        if ((unsigned)x >= (unsigned)w || (unsigned)y >= (unsigned)h) return;
        uint32_t& d = o[y * w + x];
        const int r = std::min(255, (int)((d >> 16) & 255) + (int)((c >> 16) & 255));
        const int g = std::min(255, (int)((d >> 8) & 255) + (int)((c >> 8) & 255));
        const int b = std::min(255, (int)(d & 255) + (int)(c & 255));
        d = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    }
    static void stamp(uint32_t* o, int w, int h, int x, int y, int sz, uint32_t c)
    {
        for (int j = 0; j < sz; ++j)
            for (int i = 0; i < sz; ++i) glow(o, w, h, x + i, y + j, c);
    }
    static void fill(uint32_t* o, int w, int h, int x, int y, int cw, int ch, uint32_t c)
    {
        const int x0 = std::max(0, x), y0 = std::max(0, y), x1 = std::min(w, x + cw), y1 = std::min(h, y + ch);
        for (int yy = y0; yy < y1; ++yy) std::fill(o + yy * w + x0, o + yy * w + x1, c);
    }
    static void disc(uint32_t* o, int w, int h, float cx, float cy, float rad, uint32_t c)
    {
        const int R = (int)rad, r2 = R * R;
        for (int y = (int)cy - R; y <= (int)cy + R; ++y)
            for (int x = (int)cx - R; x <= (int)cx + R; ++x)
            {
                const int dx = x - (int)cx, dy = y - (int)cy;
                if (dx * dx + dy * dy <= r2) glow(o, w, h, x, y, c);
            }
    }
    static void bezel(uint32_t* o, int w, int h, float cx, float cy, float rad, uint32_t c)
    {
        for (int i = 0; i < 360; ++i)
        {
            const float a = (float)i * kPi / 180.0f;
            glow(o, w, h, (int)(cx + std::cos(a) * rad), (int)(cy + std::sin(a) * rad), c);
        }
    }
    static void stroke(uint32_t* o, int w, int h, int x0, int y0, int x1, int y1, uint32_t c, bool thick)
    {
        int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
        int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy, n = 0;
        for (;;)
        {
            glow(o, w, h, x0, y0, c);
            if (thick) { glow(o, w, h, x0 + 1, y0, c); glow(o, w, h, x0, y0 + 1, c); }
            if (x0 == x1 && y0 == y1) break;
            if (++n > w + h) break;
            const int e2 = 2 * e;
            if (e2 >= dy) { e += dy; x0 += sx; }
            if (e2 <= dx) { e += dx; y0 += sy; }
        }
    }
    void loop(uint32_t* o, int w, int h, const Analysis& au, const ShowKnobs& k, float cx, float cy, float rad, float amp)
    {
        const uint32_t col = tone(lookColour(k.look, 0.85f, 0.1f), k, 1.0f);
        const int N = 160;
        int px = -1, py = -1;
        float sm = 0;
        for (int i = 0; i <= N; ++i)
        {
            const int s = (i % N) * (Analysis::kWave - 1) / N;
            const float v = 0.5f * (au.waveL[s] + au.waveR[s]);
            sm += (v - sm) * 0.45f;
            const float a = (float)(i % N) / N * 2.0f * kPi - kPi * 0.5f;
            const float rr = rad + std::max(-1.0f, std::min(1.0f, sm)) * amp;
            const int x = (int)(cx + std::cos(a) * rr), y = (int)(cy + std::sin(a) * rr);
            if (i > 0) stroke(o, w, h, px, py, x, y, col, false);
            px = x; py = y;
        }
    }

    void respawn(Star& st, bool anywhere)
    {
        const float a = (rnd() & 255) * (2.0f * kPi / 256.0f);
        const float rad = 0.12f + 0.88f * ((rnd() >> 8) * (1.0f / 16777216.0f));
        st.x = std::cos(a) * rad; st.y = std::sin(a) * rad;
        st.z = anywhere ? (0.08f + 0.92f * ((rnd() >> 8) * (1.0f / 16777216.0f))) : (burst_ > 0 ? 0.28f : 1.0f);
        st.tint = (rnd() >> 8) * (1.0f / 16777216.0f);
        if (burst_ > 0) --burst_;
    }
    uint32_t rnd() { rng_ = rng_ * 1664525u + 1013904223u; return rng_; }
    float sn(float t) const
    {
        int i = (int)(t * (256.0f / (2.0f * kPi)));
        return sin_[i & 255];
    }

    float sin_[256];
    float spin_ = 0, time_ = 0, cityAcc_ = 0;
    float ringV_[kBands] = {}, ringPk_[kBands] = {}, ringVel_[kBands] = {};
    float city_[kCityZ][kCityX] = {};
    float cityV_[kCityX] = {}, cityPk_[kCityX] = {}, cityVel_[kCityX] = {};
    uint8_t heat_[kFH][kFW] = {};
    Star star_[kStars] = {};
    Drop drop_[kDrops] = {};
    uint32_t rng_ = 0xC0FFEEu, frame_ = 1;
    int cityHead_ = 0, burst_ = 0;
    bool starsReady_ = false, bassHot_ = false, rainReady_ = false;
};

} // namespace mc
#endif
