// Three original software-rendered scenes. All work runs on the picture thread.
#pragma once
#include "mc_show.h"

namespace mc {

class Studio
{
public:
    enum Scene { Aurora, Strata, Iris };

    void draw(Scene scene, uint32_t* out, int w, int h, const Analysis& audio, const ShowKnobs& k, float hue)
    {
        const float low = audio.bar(40, 190, k.fs), mid = audio.bar(240, 2000, k.fs);
        const float high = audio.bar(2500, 11500, k.fs);
        // Longer trails give each musical gesture a longer release.
        const float release = 1.0f - std::exp(-k.dt / (0.28f + 0.20f * k.trails));
        follow(bass_, low, release); follow(body_, mid, release); follow(air_, high, release);
        phase_ = std::fmod(phase_ + k.dt * k.speed * (0.30f + 0.28f * body_), 2000.0f * kPi);
        makeInk(scene, k, hue);
        if (scene == Iris) { iris(out, w, h, k); return; }

        float bands[32];
        for (int i = 0; i < 32; ++i)
            bands[i] = audio.bar(55.0f * std::pow(180.0f, i / 32.0f),
                                 55.0f * std::pow(180.0f, (i + 1) / 32.0f), k.fs);
        for (int x = 0; x < w; ++x)
        {
            const float u = (float)x / std::max(1, w - 1);
            const float pos = u * 31;
            const int b = (int)pos;
            const float band = bands[b] + (bands[std::min(31, b + 1)] - bands[b]) * (pos - b);
            if (scene == Aurora) auroraColumn(out + x, w, h, u, band, k);
            else strataColumn(out + x, w, h, u, band, k);
        }
    }

private:
    float phase_ = 0, bass_ = 0, body_ = 0, air_ = 0;
    uint32_t ink_[256] = {};
    struct Polar { uint16_t radius, angle; };
    std::vector<Polar> polar_;
    int polarW_ = 0, polarH_ = 0;

    static void follow(float& value, float target, float release)
    {
        value += (target - value) * (target > value ? 0.78f : release);
    }
    uint32_t ink(float level) const { return ink_[std::clamp((int)level, 0, 255)]; }

    void makeInk(Scene scene, const ShowKnobs& k, float hue)
    {
        static constexpr Rgb paper[3][6] = {
            {{5,8,22},{26,29,70},{46,62,115},{28,166,171},{129,237,194},{250,238,207}},
            {{10,15,32},{42,41,72},{92,67,103},{178,100,113},{241,164,121},{255,225,170}},
            {{7,9,22},{21,24,64},{66,43,128},{131,72,187},{233,139,153},{255,229,184}}
        };
        const float angle = hue * kPi / 180.0f;
        const float co = std::cos(angle), si = std::sin(angle);
        for (int i = 0; i < 256; ++i)
        {
            const float t = i / 255.0f, p = t * 5.0f;
            const int j = std::min(4, (int)p);
            const Rgb a = paper[scene][j], b = paper[scene][j + 1];
            const float f = p - j;
            Rgb c = {a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f};
            if (k.look != kGreen)
            {
                c = lookColour(k.look, t, t);
                const float gain = 0.045f + 0.955f * t;
                c = {c.r * gain, c.g * gain, c.b * gain};
            }
            // Rotate chroma about neutral grey once per palette, outside the drawing loops.
            const float y = (c.r + c.g + c.b) / 3.0f;
            const float u = c.r - y, v = (c.g - c.b) * 0.57735027f;
            const float r = k.colour * (co * u - si * v);
            const float gb = k.colour * 1.7320508f * (si * u + co * v);
            ink_[i] = pack({y + r, y + (gb - r) * 0.5f, y - (gb + r) * 0.5f}, k.light);
        }
    }

    void auroraColumn(uint32_t* out, int stride, int h, float u, float band, const ShowKnobs& k) const
    {
        const float sweep = (0.65f + 0.35f * k.motion) * u;
        const float fold = std::sin(11.0f * sweep - phase_ + 1.35f * std::sin(5.0f * sweep + phase_));
        const float hem = 0.56f + 0.15f * std::sin(6.0f * sweep + phase_) + 0.08f * fold
                        - 0.12f * bass_ + 0.05f * band * k.wave;
        const float back = 0.31f + 0.12f * std::sin(8.0f * sweep - phase_ * 0.6f) - 0.05f * fold;
        const float rays = 0.5f + 0.5f * std::sin(u * (k.thin ? 310 : 180) + 7 * fold + phase_);
        const float power = (100 + 48 * band + 30 * body_) * (0.76f + 0.24f * rays);
        for (int y = 0; y < h; ++y)
        {
            const float v = (float)y / h;
            const float a = (v - hem) * (v < hem ? 8.0f : 49.0f);
            const float b = (v - back) * (v < back ? 12.0f : 30.0f);
            out[y * stride] = ink(8 + 12 * (1 - v) + power / (1 + a*a) +
                                  (52 + 26 * air_) / (1 + b*b) + 33 / (1 + 18*a*a));
        }
    }

    void strataColumn(uint32_t* out, int stride, int h, float u, float band, const ShowKnobs& k) const
    {
        // Back-to-front silhouettes, each cut into fine contour steps.
        float ridge[8];
        for (int i = 0; i < 8; ++i)
        {
            const float z = i / 7.0f, a = u * (5.5f + 2 * k.motion) + 0.41f * i;
            ridge[i] = 0.30f + 0.70f*z + (0.065f + 0.035f*z) * std::sin(a + phase_ * (0.4f + z))
                     + 0.036f * std::sin(2.1f*a - phase_) - k.wave * (0.05f*band + 0.045f*bass_*z);
        }
        int layer = -1;
        for (int y = 0; y < h; ++y)
        {
            const float v = (float)y / h;
            while (layer < 7 && v >= ridge[layer + 1]) ++layer;
            if (layer < 0) { out[y * stride] = ink(20 + v * 255); continue; }
            const float depth = std::max(0.0f, v - ridge[layer]);
            const float line = depth * (k.thin ? 100 : 68);
            const float contour = std::max(0.0f, 1.0f - 4.0f * (line - std::floor(line)));
            const float rim = std::max(0.0f, 1.0f - depth * h * 0.55f);
            out[y * stride] = ink(146 - 14 * layer - 270 * depth + (15 + 20*air_)*contour + (49 + 28*band)*rim);
        }
    }

    void iris(uint32_t* out, int w, int h, const ShowKnobs& k)
    {
        if (w != polarW_ || h != polarH_)
        {
            polarW_ = w; polarH_ = h; polar_.resize((size_t)w * h);
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            {
                const float dx = (2*x + 1.0f - w) / h, dy = (2*y + 1.0f - h) / h;
                polar_[y*w+x] = {(uint16_t)std::min(65535.0f, std::hypot(dx, dy) * 20000),
                                 (uint16_t)((std::atan2(dy, dx) / (2*kPi) + 0.5f) * 65535)};
            }
        }
        const float aperture = 0.14f + 0.16f * bass_ * k.wave;
        const float blades = (float)(8 + 2 * k.mirror + (k.thin ? 4 : 0));
        const float turn = phase_ * (0.16f + 0.15f * k.motion);
        for (int i = 0; i < w*h; ++i)
        {
            const float r = polar_[i].radius * 0.00005f, angle = polar_[i].angle / 65535.0f;
            const float a = angle * blades + turn + r * (1.15f + 0.45f * k.motion);
            const float facet = a - std::floor(a);
            const float inner = aperture + 0.085f * facet, outer = 0.91f - 0.11f * facet;
            float v = 10 + 18 * std::max(0.0f, 1.0f - r);
            if (r >= inner && r < outer)
            {
                const float z = (r-inner) / (outer-inner);
                const float shine = 1.0f - std::min(1.0f, std::fabs(z - 0.55f + 0.37f*facet) * 3.4f);
                v = 38 + 84*facet + 70*shine*shine + 26*body_ + 24*z;
                if (facet < 0.018f || r - inner < 0.009f) v += 54 + 30*air_;
            }
            const float halo = (r - 0.96f) * 100;
            out[i] = ink(v + 49.0f / (1 + halo*halo));
        }
    }
};
} // namespace mc
