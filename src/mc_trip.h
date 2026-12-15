// mc_trip.h - the trip: every frame is the last frame, bent a little, with today's sound drawn on top.
//
//   last picture --> warp through a 32 x 20 mesh (zoom, rot, warp, stretch: per-vertex equations) --> x decay
//       --> motion vectors, shapes, custom waves, the main wave, centre, borders --> keep as the new "last picture"
//       --> for the screen only: video echo, gamma, brighten / darken / solarize / invert, our colour knobs, mirror
//
// Pixels are four int16 (R G B 0), 1.0 = kOne: enough steps that long trails fade to black instead of sticking.
// While two presets blend, both run; their meshes and their screen settings are mixed, both draw at part strength.
// Written for this plugin from the published preset authoring guide; no player's code was copied.
// SPDX-License-Identifier: MIT
#ifndef MC_TRIP_H
#define MC_TRIP_H

#include "mc_preset.h"

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
  #include <arm_neon.h>
  #define MC_NEON 1
#endif

namespace mc {

constexpr int kOne = 16320;                                 // 255 << 6

struct Look                                                 // the settings panel, as the engine needs it
{
    float speed = 1, motion = 1, trails = 0, wave = 1, hue = 0, colour = 1, light = 1;
    int   mirror = 0;                                       // 0 off, 1 left / right, 2 four ways, 3 kaleidoscope
};

class Trip
{
public:
    static constexpr int kGX = 32, kGY = 20;

    int width() const { return w_; }
    int height() const { return h_; }

    void resize(int w, int h)                               // keeps the picture (scaled): a detail change is not a flash
    {
        if (w == w_ && h == h_) return;
        std::vector<int16_t> a((size_t)(w * h * 4), 0);
        if (w_ > 0)
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    std::memcpy(&a[(size_t)(y * w + x) * 4], &cur_[(size_t)((y * h_ / h) * w_ + x * w_ / w) * 4], 8);
        cur_.swap(a);
        prev_.assign((size_t)(w * h * 4), 0);
        w_ = w; h_ = h; map_.clear();
    }
    void clear() { std::fill(cur_.begin(), cur_.end(), (int16_t)0); }

    void show(std::shared_ptr<Preset> p, float blendSeconds)
    {
        old_ = blendSeconds > 0.05f ? now_ : nullptr;
        now_ = std::move(p);
        blend_ = 0.0f; blendLen_ = std::max(0.05f, blendSeconds); age_ = 0.0f;
    }
    bool ready() const { return now_ != nullptr && w_ > 0; }

    void render(const Analysis& au, const Look& look, float dt, float presetSeconds)
    {
        if (!ready()) return;
        const float k = std::min(dt * 30.0f, 3.0f);         // presets are written for 30 frames a second
        time_ += dt * look.speed; frame_ += k * look.speed; age_ += dt;
        if (time_ > 36000.0) time_ -= 36000.0;
        Feed f;
        f.time = time_; f.frame = std::floor(frame_); f.progress = std::min(1.0f, age_ / std::max(1.0f, presetSeconds));
        f.bass = au.bass; f.mid = au.mid; f.treb = au.treb; f.bassAtt = au.bassAtt; f.midAtt = au.midAtt; f.trebAtt = au.trebAtt;

        float mix = 1.0f;
        if (old_)
        {
            blend_ += dt / blendLen_;
            if (blend_ >= 1.0f) old_.reset();
            else mix = blend_ * blend_ * (3.0f - 2.0f * blend_);
        }
        const float amount = k * look.speed * look.motion;
        Screen s = runPreset(*now_, f, amount, uvA_);
        if (old_)
        {
            const Screen o = runPreset(*old_, f, amount, uvB_);
            for (int i = 0; i < (kGX + 1) * (kGY + 1) * 2; ++i) uvA_[i] = uvB_[i] + (uvA_[i] - uvB_[i]) * mix;
            const float decay = o.decay + (s.decay - o.decay) * mix, gamma = o.gamma + (s.gamma - o.gamma) * mix;
            const float shader = o.shader + (s.shader - o.shader) * mix;
            const float echo = mix < 0.5f ? o.echoA * (1 - 2 * mix) : s.echoA * (2 * mix - 1);
            if (mix < 0.5f) s = o;
            s.decay = decay; s.gamma = gamma; s.shader = shader; s.echoA = echo;
        }
        float d = s.decay;
        if (look.trails >= 0) d += std::max(0.0f, 0.995f - d) * look.trails;
        else d *= 1.0f + 0.3f * look.trails;
        d = std::pow(std::max(0.0f, std::min(1.0f, d)), k);

        std::swap(cur_, prev_);
        warpPass(s.wrap, d);
        budget_ = 1500000;                                  // pixels of drawing a frame: a wild preset cannot run away
        if (old_) drawPreset(*old_, f, au, look, 1.0f - mix);
        drawPreset(*now_, f, au, look, mix);
        screen_ = s;
    }

    // The finished picture as 0x00RRGGBB, w x h.
    void compose(uint32_t* out, const Look& look)
    {
        uint8_t lut[1024];                                  // gamma and the four flags in one table
        const Screen& s = screen_;
        for (int i = 0; i < 1024; ++i)
        {
            float c = std::min(1.0f, (float)i / 1020.0f * s.gamma);
            if (s.brighten) c = std::sqrt(c);
            if (s.darken) c = c * c;
            if (s.solarize) c = 4.0f * c * (1.0f - c);
            if (s.invert) c = 1.0f - c;
            lut[i] = (uint8_t)std::lround(std::max(0.0f, std::min(1.0f, c)) * 255.0f);
        }
        int m[9];
        const bool colour = matrix(look, s.shader, m);
        const int ea = (int)(std::max(0.0f, std::min(1.0f, s.echoA)) * 256.0f);
        const bool fx = (s.echoO & 1) != 0, fy = (s.echoO & 2) != 0;
        const float ez = 1.0f / std::max(0.05f, s.echoZ);
        if (look.mirror) tmp_.resize((size_t)(w_ * h_));
        uint32_t* dst = look.mirror ? tmp_.data() : out;
        for (int y = 0; y < h_; ++y)
        {
            const int16_t* p = &cur_[(size_t)(y * w_) * 4];
            uint32_t* o = dst + (size_t)(y * w_);
            int ey = 0, ex0 = 0, exs = 0;
            if (ea > 0)
            {
                float v = ((float)y + 0.5f) / (float)h_ - 0.5f;
                if (fy) v = -v;
                ey = wrapi((int)std::floor((v * ez + 0.5f) * (float)h_), h_);
                exs = (int)((fx ? -ez : ez) * 65536.0f);
                ex0 = (int)((-0.5f * (fx ? -ez : ez) + 0.5f) * (float)w_ * 65536.0f);
            }
            for (int x = 0; x < w_; ++x, p += 4)
            {
                int r = p[0], g = p[1], b = p[2];
                if (ea > 0)
                {
                    const int16_t* e = &cur_[(size_t)(ey * w_ + wrapi((ex0 + exs * x) >> 16, w_)) * 4];
                    r += ((e[0] - r) * ea) >> 8; g += ((e[1] - g) * ea) >> 8; b += ((e[2] - b) * ea) >> 8;
                }
                r = lut[(r >> 4) & 1023]; g = lut[(g >> 4) & 1023]; b = lut[(b >> 4) & 1023];
                if (colour)
                {
                    const int R = (m[0] * r + m[1] * g + m[2] * b) >> 12;
                    const int G = (m[3] * r + m[4] * g + m[5] * b) >> 12;
                    const int B = (m[6] * r + m[7] * g + m[8] * b) >> 12;
                    r = clip(R); g = clip(G); b = clip(B);
                }
                o[x] = (uint32_t)((r << 16) | (g << 8) | b);
            }
        }
        if (look.mirror) mirrorPass(dst, out, look.mirror);
    }

private:
    struct Screen
    {
        float decay = 1, gamma = 1, echoZ = 1, echoA = 0, shader = 0;
        int   echoO = 0;
        bool  wrap = true, brighten = false, darken = false, solarize = false, invert = false;
    };
    struct Ink { float r, g, b, a; bool add; };
    struct Corner { float x, y, c[6]; };                    // colour r g b a, texture u v

    static int clip(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }
    static int wrapi(int v, int n) { v %= n; return v < 0 ? v + n : v; }
    static int lim(int v, int n) { return v < 0 ? 0 : (v >= n ? n - 1 : v); }
    static int16_t cap(float v) { return (int16_t)(v < 0 ? 0.0f : (v > (float)kOne ? (float)kOne : v)); }
    static float sane(double v, float lo, float hi) { return v > lo ? (v < hi ? (float)v : hi) : lo; }   // NaN -> lo

    // Per-frame + per-vertex equations of one preset -> where each mesh corner reads the last picture (0..1).
    Screen runPreset(Preset& p, const Feed& f, float amount, float* uv)
    {
        p.runFrame(f);
        Screen s;
        s.decay = sane(p.F(F_decay), 0, 1); s.gamma = sane(p.F(F_gamma), 0, 8); s.echoZ = sane(p.F(F_echo_zoom), 0.05f, 50);
        s.echoA = sane(p.F(F_echo_alpha), 0, 1); s.echoO = (int)sane(p.F(F_echo_orient), 0, 1000) & 3; s.shader = sane(p.shader, 0, 1);
        s.wrap = p.F(F_wrap) > 0.5; s.brighten = p.F(F_brighten) > 0.5; s.darken = p.F(F_darken) > 0.5;
        s.solarize = p.F(F_solarize) > 0.5; s.invert = p.F(F_invert) > 0.5;

        static const int src[10] = { F_zoom, F_zoomexp, F_rot, F_warp, F_cx, F_cy, F_dx, F_dy, F_sx, F_sy };
        double v[10];
        for (int i = 0; i < 10; ++i) v[i] = p.F(src[i]);
        const float ay = (float)h_ / (float)w_, diag = 1.0f / std::sqrt(1.0f + ay * ay);
        const float t = (float)std::fmod(f.time * p.warpSpeed, 6283.18530718), inv = (float)(1.0 / p.warpScale);
        const float f0 = 11.68f + 4.0f * std::cos(t * 1.413f + 10), f1 = 8.77f + 3.0f * std::cos(t * 1.113f + 7);
        const float f2 = 10.54f + 3.0f * std::cos(t * 1.233f + 3), f3 = 11.49f + 4.0f * std::cos(t * 0.933f + 5);
        const bool code = !p.vertex.empty();
        float lastRot = 1e9f, cr = 1, sr = 0;
        for (int j = 0; j <= kGY; ++j)
            for (int i = 0; i <= kGX; ++i)
            {
                const float x = 2.0f * (float)i / kGX - 1.0f, y = 1.0f - 2.0f * (float)j / kGY;       // y up, as in the preset maths
                const float rad = std::sqrt(x * x + y * y * ay * ay) * diag;
                if (code)
                {
                    for (int n = 0; n < 10; ++n) p.pv[p.p_v[n]] = v[n];
                    p.pv[p.p_x] = x * 0.5 + 0.5; p.pv[p.p_y] = 0.5 - y * 0.5; p.pv[p.p_rad] = rad;
                    p.pv[p.p_ang] = (i == kGX / 2 && j == kGY / 2) ? 0.0 : std::atan2(y * ay, x);
                    p.vertex.run(p.pv);
                }
                auto V = [&](int n) { return (float)(code ? p.pv[p.p_v[n]] : v[n]); };
                const float zoom = sane(V(0), 0.01f, 100), ze = sane(V(1), 0.01f, 100), rot = V(2), wp = V(3), cx = V(4), cy = V(5);
                const float z = 1.0f / (ze == 1.0f ? zoom : std::pow(zoom, std::pow(ze, rad * 2.0f - 1.0f)));
                float u = x * 0.5f * z + 0.5f, w = -y * 0.5f * z + 0.5f;
                const float sx = V(8), sy = V(9);
                u = (u - cx) / (std::fabs(sx) < 0.01f ? 0.01f : sx) + cx;
                w = (w - cy) / (std::fabs(sy) < 0.01f ? 0.01f : sy) + cy;
                if (wp != 0.0f)
                {
                    const float q = wp * 0.0035f;
                    u += q * std::sin(t * 0.333f + inv * (x * f0 - y * f3)) + q * std::cos(t * 0.753f - inv * (x * f1 - y * f2));
                    w += q * std::cos(t * 0.375f - inv * (x * f2 + y * f1)) + q * std::sin(t * 0.825f + inv * (x * f0 + y * f3));
                }
                if (rot != lastRot) { cr = std::cos(rot); sr = std::sin(rot); lastRot = rot; }
                const float ru = u - cx, rw = (w - cy) * ay;
                u = ru * cr - rw * sr + cx - V(6);
                w = (ru * sr + rw * cr) / ay + cy - V(7);
                const float hu = x * 0.5f + 0.5f, hw = 0.5f - y * 0.5f;
                *uv++ = sane(hu + (u - hu) * amount, -7.5f, 8.5f);
                *uv++ = sane(hw + (w - hw) * amount, -7.5f, 8.5f);
            }
        return s;
    }

    inline void fetch(int u, int v, bool wrap, int dm, int16_t* o) const           // any position, plain C
    {
        int x0 = u >> 16, y0 = v >> 16, x1 = x0 + 1, y1 = y0 + 1;
        if (wrap) { x0 = wrapi(x0, w_); x1 = wrapi(x1, w_); y0 = wrapi(y0, h_); y1 = wrapi(y1, h_); }
        else { x0 = lim(x0, w_); x1 = lim(x1, w_); y0 = lim(y0, h_); y1 = lim(y1, h_); }
        const int fx = (u & 65535) >> 1, fy = (v & 65535) >> 1;
        const int16_t* a = &prev_[(size_t)(y0 * w_ + x0) * 4]; const int16_t* b = &prev_[(size_t)(y0 * w_ + x1) * 4];
        const int16_t* c = &prev_[(size_t)(y1 * w_ + x0) * 4]; const int16_t* d = &prev_[(size_t)(y1 * w_ + x1) * 4];
        for (int k = 0; k < 4; ++k)
        {
            const int l = a[k] + (((c[k] - a[k]) * fy + 16384) >> 15), r = b[k] + (((d[k] - b[k]) * fy + 16384) >> 15);
            o[k] = (int16_t)(((l + (((r - l) * fx + 16384) >> 15)) * dm + 16384) >> 15);
        }
    }

    void warpPass(bool wrap, float decay)
    {
        const int dm = std::min(32767, (int)(decay * 32768.0f));
        const int W = w_, H = h_;
        for (int y = 0; y < H; ++y)
        {
            const float gy = ((float)y + 0.5f) * kGY / (float)H;
            const int j = std::min(kGY - 1, (int)gy);
            const float ty = gy - (float)j;
            const float* a = uvA_ + j * (kGX + 1) * 2;
            const float* b = a + (kGX + 1) * 2;
            int16_t* o = &cur_[(size_t)(y * W) * 4];
            int x = 0;
            for (int i = 0; i < kGX; ++i)
            {
                const int xe = (i + 1) * W / kGX;
                if (xe <= x) continue;
                const float u0 = a[2 * i] + (b[2 * i] - a[2 * i]) * ty, u1 = a[2 * i + 2] + (b[2 * i + 2] - a[2 * i + 2]) * ty;
                const float v0 = a[2 * i + 1] + (b[2 * i + 1] - a[2 * i + 1]) * ty, v1 = a[2 * i + 3] + (b[2 * i + 3] - a[2 * i + 3]) * ty;
                const float s = ((float)x + 0.5f) * kGX / (float)W - (float)i;
                int u = (int)(((u0 + (u1 - u0) * s) * (float)W - 0.5f) * 65536.0f);
                int v = (int)(((v0 + (v1 - v0) * s) * (float)H - 0.5f) * 65536.0f);
                const int su = (int)((u1 - u0) * (float)kGX * 65536.0f);
                const int sv = (int)((v1 - v0) * (float)kGX * (float)H / (float)W * 65536.0f);
                for (; x < xe; ++x, o += 4, u += su, v += sv)
                {
                    const int ix = u >> 16, iy = v >> 16;
                    if ((unsigned)ix >= (unsigned)(W - 1) || (unsigned)iy >= (unsigned)(H - 1)) { fetch(u, v, wrap, dm, o); continue; }
#ifdef MC_NEON
                    const int16_t* p = &prev_[(size_t)(iy * W + ix) * 4];
                    const int16x8_t top = vld1q_s16(p), bot = vld1q_s16(p + W * 4);
                    const int16x8_t m = vaddq_s16(top, vqrdmulhq_n_s16(vsubq_s16(bot, top), (int16_t)((v & 65535) >> 1)));
                    const int16x4_t l = vget_low_s16(m), r = vget_high_s16(m);
                    const int16x4_t c = vadd_s16(l, vqrdmulh_n_s16(vsub_s16(r, l), (int16_t)((u & 65535) >> 1)));
                    vst1_s16(o, vqrdmulh_n_s16(c, (int16_t)dm));
#else
                    fetch(u, v, false, dm, o);
#endif
                }
            }
        }
    }

    // ----- drawing onto the picture ----------------------------------------------------------------------------------
    void dot(int x, int y, const Ink& k, float cover)
    {
        if ((unsigned)x >= (unsigned)w_ || (unsigned)y >= (unsigned)h_) return;
        int16_t* p = &cur_[(size_t)(y * w_ + x) * 4];
        const float a = k.a * cover;
        const float c[3] = { k.r, k.g, k.b };
        for (int i = 0; i < 3; ++i)
            p[i] = k.add ? (int16_t)std::min(kOne, p[i] + (int)(c[i] * a * kOne)) : (int16_t)(p[i] + (int)((c[i] * kOne - p[i]) * a));
    }
    void line(float x0, float y0, float x1, float y1, const Ink& k, bool thick)                       // antialiased, in pixels
    {
        const float far_ = 4.0f * (float)w_;
        if (!(std::fabs(x0) < far_ && std::fabs(y0) < far_ && std::fabs(x1) < far_ && std::fabs(y1) < far_)) return;
        const float dx = x1 - x0, dy = y1 - y0;
        const bool flat = std::fabs(dx) >= std::fabs(dy);
        const int n = std::max(1, (int)std::ceil(flat ? std::fabs(dx) : std::fabs(dy)));
        const float px = dx / (float)n, py = dy / (float)n;
        if ((budget_ -= n * 2) < 0) return;
        for (int i = 0; i < n; ++i, x0 += px, y0 += py)
        {
            const float m = flat ? y0 : x0;
            const int a = (int)std::floor(m), c = (int)std::floor(flat ? x0 : y0);
            const float fr = m - (float)a;
            auto put = [&](int o, float cover) { if (flat) dot(c, a + o, k, cover); else dot(a + o, c, k, cover); };
            if (thick) { put(-1, 1.0f - fr); put(0, 1.0f); put(1, 1.0f); put(2, fr); }
            else       { put(0, 1.0f - fr); put(1, fr); }
        }
    }
    void spot(float x, float y, const Ink& k, bool thick)
    {
        if (!(std::fabs(x) < 1e5f && std::fabs(y) < 1e5f)) return;
        const int a = (int)std::floor(x), b = (int)std::floor(y);
        const float fx = x - (float)a, fy = y - (float)b;
        dot(a, b, k, thick ? 1 : (1 - fx) * (1 - fy)); dot(a + 1, b, k, thick ? 1 : fx * (1 - fy));
        dot(a, b + 1, k, thick ? 1 : (1 - fx) * fy); dot(a + 1, b + 1, k, thick ? 1 : fx * fy);
    }
    float X(float c) const { return (c * 0.5f + 0.5f) * (float)w_ - 0.5f; }       // -1..1 -> pixels
    float Y(float c) const { return (0.5f - c * 0.5f) * (float)h_ - 0.5f; }       // up is positive

    void drawPreset(Preset& p, const Feed& f, const Analysis& au, const Look& look, float strength)
    {
        motionVectors(p, strength);
        for (CustomShape& s : p.shapes) if (s.on) shape(s, p, f, strength);
        for (CustomWave& w : p.waves) if (w.on) customWave(w, p, f, au, look, strength);
        mainWave(p, f, au, look, strength);
        if (p.F(F_darken_center) > 0.5) darkCentre(strength);
        const float ob = sane(p.F(F_ob_size), 0, 1), ib = sane(p.F(F_ib_size), 0, 1);
        border(0, ob, p, F_ob_r, strength);
        border(ob, ob + ib, p, F_ib_r, strength);
    }

    void motionVectors(Preset& p, float strength)
    {
        const float a = sane(p.F(F_mv_a), 0, 1) * strength;
        if (a < 0.002f) return;
        const int nx = (int)sane(p.F(F_mv_x), 0, 64), ny = (int)sane(p.F(F_mv_y), 0, 48);
        const Ink k{ sane(p.F(F_mv_r), 0, 1), sane(p.F(F_mv_g), 0, 1), sane(p.F(F_mv_b), 0, 1), a, false };
        const float l = sane(p.F(F_mv_l), 0, 5), ox = sane(p.F(F_mv_dx), -1, 1), oy = sane(p.F(F_mv_dy), -1, 1);
        for (int j = 0; j < ny; ++j)
            for (int i = 0; i < nx; ++i)
            {
                const float x = ((float)i + 0.25f) / ((float)nx - 0.5f) + ox, y = ((float)j + 0.25f) / ((float)ny - 0.5f) - oy;
                if (x <= 0.0f || x >= 1.0f || y <= 0.0f || y >= 1.0f) continue;
                const int cx = (int)(x * kGX), cy = (int)(y * kGY);
                const float* m = uvA_ + (cy * (kGX + 1) + cx) * 2;
                const float dx = (m[0] - (float)cx / kGX) * l * (float)w_, dy = (m[1] - (float)cy / kGY) * l * (float)h_;
                line(x * (float)w_, y * (float)h_, x * (float)w_ + dx, y * (float)h_ + dy, k, false);
            }
    }

    void mainWave(Preset& p, const Feed& f, const Analysis& au, const Look& look, float strength)
    {
        float a = sane(p.F(F_wave_a), 0, 1);
        const float vol = (float)(f.bass + f.mid + f.treb) / 3.0f;
        if (p.modAlpha) a *= sane((vol - p.modStart) / std::max(0.01, p.modEnd - p.modStart), 0, 1);
        const int mode = (int)sane(p.F(F_wave_mode), 0, 1000) & 7;
        if (mode == 2 || mode == 5) a *= 0.3f;
        if (mode == 3) a *= sane(0.4 * f.treb * f.treb, 0, 1);
        a *= look.wave < 0.02f ? 0.0f : strength;
        if (a < 0.004f) return;
        float r = sane(p.F(F_wave_r), 0, 1), g = sane(p.F(F_wave_g), 0, 1), b = sane(p.F(F_wave_b), 0, 1);
        if (p.F(F_wave_brighten) > 0.5)
        {
            const float m = std::max(r, std::max(g, b));
            if (m > 0.01f) { r /= m; g /= m; b /= m; }
        }
        const Ink k{ r, g, b, a, p.F(F_wave_additive) > 0.5 };
        const bool dots = p.F(F_wave_usedots) > 0.5, thick = p.F(F_wave_thick) > 0.5;

        constexpr int N = Analysis::kWave;
        float L[N], R[N];
        const float sm = sane(p.waveSmooth, 0, 0.98f), sc = sane(p.waveScale, 0, 20) * look.wave;
        float l = au.waveL[0], q = au.waveR[0];
        for (int i = 0; i < N; ++i)
        {
            l += (au.waveL[i] - l) * (1 - sm); q += (au.waveR[i] - q) * (1 - sm);
            L[i] = l * sc; R[i] = q * sc;
        }

        const float px = sane(p.F(F_wave_x), -4, 5) * 2 - 1, py = sane(p.F(F_wave_y), -4, 5) * 2 - 1, as = (float)h_ / (float)w_;
        float par = sane(p.F(F_wave_mystery), -100, 100);
        if ((mode == 0 || mode == 1 || mode == 4) && std::fabs(par) > 1)
        {
            par = par * 0.5f + 0.5f; par -= std::floor(par); par = par * 2 - 1;
        }
        const float t = (float)std::fmod(f.time, 628.318530718 * 10.0);
        float x[N], y[N];
        int n = 0;
        bool loop = false;
        switch (mode)
        {
            case 0:                                         // ring
                n = 240; loop = true;
                for (int i = 0; i < n; ++i)
                {
                    float w = R[i];
                    if (i < 24) { const float m = 0.5f - 0.5f * std::cos((float)i / 24.0f * kPi); w = R[i + n] * (1 - m) + w * m; }
                    const float rad = 0.5f + 0.4f * w + par, an = (float)i / (float)n * 2 * kPi + t * 0.2f;
                    x[i] = rad * std::cos(an) * as + px; y[i] = rad * std::sin(an) + py;
                }
                break;
            case 1:                                         // angle from one side, radius from the other
                n = 240;
                for (int i = 0; i < n; ++i)
                {
                    const float rad = 0.53f + 0.43f * R[i] + par, an = L[i + 32] * 1.57f + t * 2.3f;
                    x[i] = rad * std::cos(an) * as + px; y[i] = rad * std::sin(an) + py;
                }
                break;
            case 2: case 3:                                 // left against right
                n = 512;
                for (int i = 0; i < n; ++i) { x[i] = R[i] * as + px; y[i] = L[i + 32] + py; }
                break;
            case 4:                                         // handwriting
            {
                n = 360;
                const float w1 = 0.45f + 0.5f * (par * 0.5f + 0.5f), w2 = 1 - w1;
                for (int i = 0; i < n; ++i)
                {
                    x[i] = -1 + 2 * (float)i / (float)(n - 1) + px + R[i + 25] * 0.44f; y[i] = L[i] * 0.47f + py;
                    if (i > 1) { x[i] = x[i] * w2 + w1 * (2 * x[i - 1] - x[i - 2]); y[i] = y[i] * w2 + w1 * (2 * y[i - 1] - y[i - 2]); }
                }
                break;
            }
            case 5:                                         // explosion
            {
                n = 512;
                const float c = std::cos(t * 0.3f), s = std::sin(t * 0.3f);
                for (int i = 0; i < n; ++i)
                {
                    const float x0 = R[i] * L[i + 32] + L[i] * R[i + 32], y0 = R[i] * R[i] - L[i + 32] * L[i + 32];
                    x[i] = (x0 * c - y0 * s) * as + px; y[i] = x0 * s + y0 * c + py;
                }
                break;
            }
            default:                                        // 6: one line at an angle, 7: two
            {
                n = 360;
                const float an = 1.57f * par, c = std::cos(an), s = std::sin(an), ext = 1.6f;
                const float sep = mode == 7 ? std::pow(py * 0.5f + 0.5f, 2.0f) : 0.0f;
                const float ox = mode == 7 ? px : px * std::cos(an + 1.57f), oy = mode == 7 ? 0.0f : px * std::sin(an + 1.57f);
                for (int pass = 0; pass < (mode == 7 ? 2 : 1); ++pass)
                {
                    const float* W = pass ? R : L;
                    const float o = pass ? -sep : sep;
                    for (int i = 0; i < n; ++i)
                    {
                        const float u = (2 * (float)i / (float)(n - 1) - 1) * ext, w = W[i] * 0.25f + o;
                        x[i] = ox + u * c - w * s; y[i] = oy + u * s + w * c;
                    }
                    stroke(x, y, n, k, dots, thick, false);
                }
                return;
            }
        }
        stroke(x, y, n, k, dots, thick, loop);
    }
    void stroke(const float* x, const float* y, int n, const Ink& k, bool dots, bool thick, bool loop)
    {
        if (dots) { for (int i = 0; i < n; ++i) spot(X(x[i]), Y(y[i]), k, thick); return; }
        for (int i = 0; i + 1 < n; ++i) line(X(x[i]), Y(y[i]), X(x[i + 1]), Y(y[i + 1]), k, thick);
        if (loop) line(X(x[n - 1]), Y(y[n - 1]), X(x[0]), Y(y[0]), k, thick);
    }

    void customWave(CustomWave& w, Preset& p, const Feed& f, const Analysis& au, const Look& look, float strength)
    {
        w.ff.set(w.fv, f);
        for (int i = 0; i < kQ; ++i) w.fv[w.fq[i]] = p.fv[p.fq[i]];
        for (int i = 0; i < kT; ++i) w.fv[w.ft[i]] = w.tInit[i];
        w.fv[w.fr] = w.r; w.fv[w.fg] = w.g; w.fv[w.fb] = w.b; w.fv[w.fa] = w.a;
        w.frame.run(w.fv);
        w.pf.set(w.pv, f);
        for (int i = 0; i < kQ; ++i) w.pv[w.pq[i]] = w.fv[w.fq[i]];
        for (int i = 0; i < kT; ++i) w.pv[w.pt[i]] = w.fv[w.ft[i]];
        const int n = w.samples;
        float a[512], b[512];
        const float sc = (float)w.scaling * look.wave * (w.spectrum ? 6.0f : 1.0f), sm = sane(w.smoothing, 0, 0.98f);
        for (int i = 0; i < n; ++i)
        {
            if (w.spectrum) { a[i] = b[i] = au.spec[std::min(Analysis::kBins - 1, 1 + i * 400 / n)] * sc; continue; }
            const int s = i * (Analysis::kWave - 1) / n;
            a[i] = au.waveL[s] * sc; b[i] = au.waveR[std::min(Analysis::kWave - 1, s + w.sep)] * sc;
        }
        for (int i = 1; i < n; ++i) { a[i] += (a[i - 1] - a[i]) * sm; b[i] += (b[i - 1] - b[i]) * sm; }
        for (int i = n - 2; i >= 0; --i) { a[i] += (a[i + 1] - a[i]) * sm; b[i] += (b[i + 1] - b[i]) * sm; }
        float lx = 0, ly = 0;
        Vars& v = w.pv;
        for (int i = 0; i < n; ++i)
        {
            v[w.ps] = (double)i / (double)(n - 1); v[w.pv1] = a[i]; v[w.pv2] = b[i]; v[w.px] = 0.5 + a[i]; v[w.py] = 0.5 + b[i];
            v[w.pr] = w.fv[w.fr]; v[w.pg] = w.fv[w.fg]; v[w.pb] = w.fv[w.fb]; v[w.pa] = w.fv[w.fa];
            w.point.run(v);
            const Ink k{ sane(v[w.pr], 0, 1), sane(v[w.pg], 0, 1), sane(v[w.pb], 0, 1), sane(v[w.pa], 0, 1) * strength, w.additive };
            const float x = sane(v[w.px], -9, 9) * (float)w_, y = sane(v[w.py], -9, 9) * (float)h_;
            if (w.dots) spot(x, y, k, w.thick);
            else if (i > 0) line(lx, ly, x, y, k, w.thick);
            lx = x; ly = y;
        }
    }

    void shape(CustomShape& s, Preset& p, const Feed& f, float strength)
    {
        Vars& v = s.vars;
        const float as = (float)h_ / (float)w_;
        for (int n = 0; n < s.instances && budget_ > 0; ++n)
        {
            s.feed.set(v, f);
            for (int i = 0; i < S_COUNT; ++i) v[i] = s.base[i];
            for (int i = 0; i < kQ; ++i) v[s.q[i]] = p.fv[p.fq[i]];
            for (int i = 0; i < kT; ++i) v[s.t[i]] = s.tInit[i];
            v[s.inst] = n;
            s.frame.run(v);
            auto c = [&](int i) { return sane(v[i], 0, 1); };
            const int sides = (int)sane(v[S_sides], 3, 100);
            const bool add = v[S_additive] > 0.5, tex = v[S_textured] > 0.5;
            const float cx = sane(v[S_x], -9, 9) * (float)w_, cy = sane(v[S_y], -9, 9) * (float)h_, rad = sane(v[S_rad], -9, 9) * 0.5f * (float)h_;
            const float an = (float)std::fmod(v[S_ang], 6.283185307), ta = (float)std::fmod(v[S_tex_ang], 6.283185307);
            const float tz = 0.5f / std::max(0.01f, std::fabs(sane(v[S_tex_zoom], -100, 100)));
            const Corner mid{ cx, cy, { c(S_r), c(S_g), c(S_b), c(S_a) * strength, 0.5f, 0.5f } };
            Corner e[101];
            for (int i = 0; i <= sides; ++i)
            {
                const float q = 2 * kPi * (float)(i % sides) / (float)sides + kPi * 0.25f;
                e[i] = Corner{ cx + rad * std::cos(q + an), cy - rad * std::sin(q + an),
                               { c(S_r2), c(S_g2), c(S_b2), c(S_a2) * strength, 0.5f + tz * std::cos(q + ta) * as, 0.5f - tz * std::sin(q + ta) } };
            }
            if (mid.c[3] > 0.003f || e[0].c[3] > 0.003f)
                for (int i = 0; i < sides; ++i) triangle(mid, e[i], e[i + 1], add, tex);
            const Ink k{ c(S_border_r), c(S_border_g), c(S_border_b), c(S_border_a) * strength, add };
            if (k.a > 0.003f)
                for (int i = 0; i < sides; ++i) line(e[i].x, e[i].y, e[i + 1].x, e[i + 1].y, k, v[S_thick] > 0.5);
        }
    }

    void triangle(const Corner& A, const Corner& B, const Corner& C, bool add, bool tex)
    {
        const float det = (B.x - A.x) * (C.y - A.y) - (C.x - A.x) * (B.y - A.y);
        if (!(std::fabs(det) > 0.01f)) return;
        const float inv = 1.0f / det;
        const float top = std::min(A.y, std::min(B.y, C.y)), bottom = std::max(A.y, std::max(B.y, C.y));
        const int y0 = std::max(0, (int)std::ceil(top - 0.5f)), y1 = std::min(h_ - 1, (int)std::ceil(bottom - 0.5f) - 1);
        float gx[6], gy[6];                                 // how each value changes per pixel
        for (int i = 0; i < 6; ++i)
        {
            const float b = B.c[i] - A.c[i], c = C.c[i] - A.c[i];
            gx[i] = (b * (C.y - A.y) - c * (B.y - A.y)) * inv; gy[i] = (c * (B.x - A.x) - b * (C.x - A.x)) * inv;
        }
        const Corner* P[4] = { &A, &B, &C, &A };
        for (int y = y0; y <= y1; ++y)
        {
            const float fy = (float)y + 0.5f;
            float lo = 1e9f, hi = -1e9f;
            for (int i = 0; i < 3; ++i)
            {
                const Corner &p = *P[i], &q = *P[i + 1];
                if ((p.y <= fy) == (q.y <= fy)) continue;
                const float x = p.x + (fy - p.y) * (q.x - p.x) / (q.y - p.y);
                lo = std::min(lo, x); hi = std::max(hi, x);
            }
            if (lo > hi) continue;
            const int x0 = std::max(0, (int)std::ceil(std::max(lo, -1.0f) - 0.5f));
            const int x1 = std::min(w_, (int)std::ceil(std::min(hi, (float)w_ + 1) - 0.5f));
            if (x1 <= x0) continue;
            if ((budget_ -= x1 - x0) < 0) return;
            float v[6];
            for (int i = 0; i < 6; ++i) v[i] = A.c[i] + gx[i] * ((float)x0 + 0.5f - A.x) + gy[i] * (fy - A.y);
            int16_t* o = &cur_[(size_t)(y * w_ + x0) * 4];
            for (int x = x0; x < x1; ++x, o += 4)
            {
                float c[3] = { v[0] * kOne, v[1] * kOne, v[2] * kOne };
                const float a = std::max(0.0f, std::min(1.0f, v[3]));
                if (tex)
                {
                    const int tx = wrapi((int)std::floor(v[4] * (float)w_), w_), ty = wrapi((int)std::floor(v[5] * (float)h_), h_);
                    const int16_t* t = &prev_[(size_t)(ty * w_ + tx) * 4];
                    for (int i = 0; i < 3; ++i) c[i] *= (float)t[i] * (1.0f / kOne);
                }
                for (int i = 0; i < 3; ++i) o[i] = add ? cap(o[i] + c[i] * a) : cap(o[i] + (c[i] - o[i]) * a);
                for (int i = 0; i < 6; ++i) v[i] += gx[i];
            }
        }
    }

    void darkCentre(float strength)
    {
        const float r = 0.05f * (float)h_;
        const int R = (int)r + 1, cx = w_ / 2, cy = h_ / 2;
        for (int y = -R; y <= R; ++y)
            for (int x = -R; x <= R; ++x)
            {
                const float d = 1.0f - ((float)std::abs(x) + (float)std::abs(y)) / r;
                if (d > 0) dot(cx + x, cy + y, Ink{ 0, 0, 0, 3.0f / 32.0f * d * strength, false }, 1.0f);
            }
    }
    void border(float from, float to, Preset& p, int col, float strength)
    {
        const float a = sane(p.F(col + 3), 0, 1) * strength;
        if (a < 0.003f || to <= from) return;
        const Ink k{ sane(p.F(col), 0, 1), sane(p.F(col + 1), 0, 1), sane(p.F(col + 2), 0, 1), a, false };
        const int x0 = (int)(from * 0.5f * (float)w_), x1 = (int)std::ceil(to * 0.5f * (float)w_);
        const int y0 = (int)(from * 0.5f * (float)h_), y1 = (int)std::ceil(to * 0.5f * (float)h_);
        for (int y = y0; y < h_ - y0; ++y)
        {
            const bool full = y < y1 || y >= h_ - y1;
            for (int x = x0; x < w_ - x0; ++x)
            {
                if (!full && x == x1 && x1 < w_ - x1) x = w_ - x1;
                dot(x, y, k, 1.0f);
            }
        }
    }

    // ----- our own colour knobs, after everything the preset does ----------------------------------------------------
    bool matrix(const Look& k, float shader, int* m) const
    {
        float tint[3] = { 1, 1, 1 };                        // the old players' slow colour wash ("fShader")
        if (shader > 0.01f)
        {
            float top = 0;
            for (int i = 0; i < 3; ++i)
            {
                tint[i] = 0.6f + 0.3f * std::sin((float)std::fmod(time_, 6283.0) * (0.43f + 0.11f * (float)i) + 2.1f * (float)i);
                top = std::max(top, tint[i]);
            }
            for (float& c : tint) c = 1 + (c / top - 1) * shader;
        }
        if (std::fabs(k.hue) < 0.5f && std::fabs(k.colour - 1) < 0.01f && std::fabs(k.light - 1) < 0.01f && shader <= 0.01f) return false;
        const float a = k.hue * kPi / 180.0f, c = std::cos(a) * k.colour, s = std::sin(a) * k.colour;
        const float lr = 0.299f, lg = 0.587f, lb = 0.114f;  // turn around the grey axis; grey and brightness stay
        const float f[9] = { lr + c * (1 - lr) - s * lr,   lg - c * lg - s * lg,             lb - c * lb + s * (1 - lb),
                             lr - c * lr + s * 0.143f,     lg + c * (1 - lg) + s * 0.140f,   lb - c * lb - s * 0.283f,
                             lr - c * lr - s * (1 - lr),   lg - c * lg + s * lg,             lb + c * (1 - lb) + s * lb };
        for (int i = 0; i < 9; ++i) m[i] = (int)std::lround(f[i] * k.light * tint[i / 3] * 4096.0f);
        return true;
    }

    void mirrorPass(const uint32_t* s, uint32_t* o, int mode)
    {
        const int W = w_, H = h_;
        if (mode < 3)
        {
            for (int y = 0; y < H; ++y)
            {
                const uint32_t* r = s + (size_t)((mode == 2 && y >= H / 2 ? H - 1 - y : y) * W);
                uint32_t* d = o + (size_t)(y * W);
                for (int x = 0; x < (W + 1) / 2; ++x) d[x] = d[W - 1 - x] = r[x];
            }
            return;
        }
        if (map_.size() != (size_t)(W * H))                 // six wedges round the middle
        {
            map_.resize((size_t)(W * H));
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                {
                    const float dx = (float)x + 0.5f - (float)W * 0.5f, dy = (float)y + 0.5f - (float)H * 0.5f;
                    const float r = std::sqrt(dx * dx + dy * dy) * 0.84f, w = kPi / 3;
                    float a = std::fmod(std::atan2(dy, dx) + 4 * kPi, 2 * w);
                    if (a > w) a = 2 * w - a;
                    int sy = (int)((float)H * 0.5f + r * std::sin(a)) % (2 * H);
                    if (sy >= H) sy = 2 * H - 1 - sy;
                    map_[(size_t)(y * W + x)] = (uint32_t)(lim(sy, H) * W + lim((int)((float)W * 0.5f + r * std::cos(a)), W));
                }
        }
        for (size_t i = 0; i < map_.size(); ++i) o[i] = s[map_[i]];
    }

    int w_ = 0, h_ = 0, budget_ = 0;
    std::vector<int16_t> cur_, prev_;
    std::vector<uint32_t> tmp_, map_;
    float uvA_[(kGX + 1) * (kGY + 1) * 2] = {}, uvB_[(kGX + 1) * (kGY + 1) * 2] = {};
    std::shared_ptr<Preset> now_, old_;
    float blend_ = 0, blendLen_ = 1, age_ = 0, frame_ = 0;
    double time_ = 0;
    Screen screen_;
};

} // namespace mc
#endif
