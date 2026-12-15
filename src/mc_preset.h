// mc_preset.h - one .milk preset: its numbers, its equations, and the state they keep from frame to frame.
//
// Reads the open text format ("zoom=1.01", "per_frame_1=...") of the 1.x presets, including custom waves and shapes. The
// GPU shader text of 2.x presets (warp_1=, comp_1=) is ignored: there is no graphics processor for us on the MPC.
// SPDX-License-Identifier: MIT
#ifndef MC_PRESET_H
#define MC_PRESET_H

#include "mc_audio.h"
#include "mc_expr.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace mc {

// Per-frame variables: name, key in the file, default. Order = slot number in the per-frame pool.
#define MC_FRAME_VARS(X) \
    X(zoom, "zoom", 1) X(zoomexp, "fzoomexponent", 1) X(rot, "rot", 0) X(warp, "warp", 0.01) X(cx, "cx", 0.5) X(cy, "cy", 0.5) \
    X(dx, "dx", 0) X(dy, "dy", 0) X(sx, "sx", 1) X(sy, "sy", 1) X(decay, "fdecay", 0.98) X(gamma, "fgammaadj", 2) \
    X(echo_zoom, "fvideoechozoom", 2) X(echo_alpha, "fvideoechoalpha", 0) X(echo_orient, "nvideoechoorientation", 0) \
    X(wave_mode, "nwavemode", 0) X(wave_x, "wave_x", 0.5) X(wave_y, "wave_y", 0.5) X(wave_r, "wave_r", 1) X(wave_g, "wave_g", 1) \
    X(wave_b, "wave_b", 1) X(wave_a, "fwavealpha", 0.8) X(wave_mystery, "fwaveparam", 0) X(wave_usedots, "bwavedots", 0) \
    X(wave_thick, "bwavethick", 0) X(wave_additive, "badditivewaves", 0) X(wave_brighten, "bmaximizewavecolor", 1) \
    X(ob_size, "ob_size", 0.01) X(ob_r, "ob_r", 0) X(ob_g, "ob_g", 0) X(ob_b, "ob_b", 0) X(ob_a, "ob_a", 0) \
    X(ib_size, "ib_size", 0.01) X(ib_r, "ib_r", 0.25) X(ib_g, "ib_g", 0.25) X(ib_b, "ib_b", 0.25) X(ib_a, "ib_a", 0) \
    X(mv_x, "nmotionvectorsx", 12) X(mv_y, "nmotionvectorsy", 9) X(mv_dx, "mv_dx", 0) X(mv_dy, "mv_dy", 0) X(mv_l, "mv_l", 0.9) \
    X(mv_r, "mv_r", 1) X(mv_g, "mv_g", 1) X(mv_b, "mv_b", 1) X(mv_a, "mv_a", 0) \
    X(wrap, "btexwrap", 1) X(darken_center, "bdarkencenter", 0) X(brighten, "bbrighten", 0) X(darken, "bdarken", 0) \
    X(solarize, "bsolarize", 0) X(invert, "binvert", 0)

#define MC_SHAPE_VARS(X) \
    X(sides, 4) X(additive, 0) X(thick, 0) X(textured, 0) X(x, 0.5) X(y, 0.5) X(rad, 0.1) X(ang, 0) X(tex_ang, 0) X(tex_zoom, 1) \
    X(r, 1) X(g, 0) X(b, 0) X(a, 1) X(r2, 0) X(g2, 1) X(b2, 0) X(a2, 0) X(border_r, 1) X(border_g, 1) X(border_b, 1) X(border_a, 0.1)

enum FrameVar {
#define X(n, k, d) F_##n,
    MC_FRAME_VARS(X)
#undef X
    F_COUNT };
enum ShapeVar {
#define X(n, d) S_##n,
    MC_SHAPE_VARS(X)
#undef X
    S_COUNT };

struct Feed                                                 // what every piece of code may read about now
{
    double time = 0, frame = 0, progress = 0;
    double bass = 1, mid = 1, treb = 1, bassAtt = 1, midAtt = 1, trebAtt = 1;
};

constexpr int kQ = 32, kT = 8;

struct FeedSlots
{
    static constexpr int kN = 13;
    int s[kN] = {};
    void bind(Vars& v)
    {
        static const char* n[kN] = { "time", "frame", "fps", "progress", "bass", "mid", "treb", "bass_att", "mid_att", "treb_att",
                                     "meshx", "meshy", "aspecty" };
        for (int i = 0; i < kN; ++i) s[i] = v.slot(n[i]);
        const int ax = v.slot("aspectx");
        v[ax] = 1.0;
    }
    void set(Vars& v, const Feed& f) const
    {
        const double x[kN] = { f.time, f.frame, 30.0, f.progress, f.bass, f.mid, f.treb, f.bassAtt, f.midAtt, f.trebAtt, 32, 24, 1.0 };
        for (int i = 0; i < kN; ++i) v[s[i]] = x[i];
    }
};

struct CustomShape
{
    bool on = false;
    int instances = 1;
    double base[S_COUNT] = {};
    Vars vars;
    FeedSlots feed;
    int q[kQ] = {}, t[kT] = {}, inst = 0;
    double tInit[kT] = {};
    Code init, frame;
};

struct CustomWave
{
    bool on = false, spectrum = false, dots = false, thick = false, additive = false;
    int samples = 512, sep = 0;
    double scaling = 1, smoothing = 0.5, r = 1, g = 1, b = 1, a = 1;
    Vars fv, pv;                                            // per-frame, per-point
    FeedSlots ff, pf;
    int fq[kQ] = {}, ft[kT] = {}, pq[kQ] = {}, pt[kT] = {};
    int fr = 0, fg = 0, fb = 0, fa = 0, ps = 0, pv1 = 0, pv2 = 0, px = 0, py = 0, pr = 0, pg = 0, pb = 0, pa = 0;
    double tInit[kT] = {};
    Code init, frame, point;
};

class Preset
{
public:
    std::string name;
    double base[F_COUNT] = {};
    double warpSpeed = 1, warpScale = 1, waveScale = 1, waveSmooth = 0.75, modStart = 0.75, modEnd = 0.95, shader = 0;
    bool   modAlpha = false;
    bool   shaderPreset = false;                            // a 2.x preset: we show its base layer only
    int    skipped = 0;                                     // statements that did not parse

    Vars fv, pv;                                            // per-frame and per-vertex variables
    FeedSlots ff, pf;
    int fq[kQ] = {}, pq[kQ] = {}, p_x = 0, p_y = 0, p_rad = 0, p_ang = 0;
    int p_v[10] = {};                                       // zoom zoomexp rot warp cx cy dx dy sx sy
    double qInit[kQ] = {};
    Code init, frame, vertex;
    CustomShape shapes[4];
    CustomWave  waves[4];

    static std::shared_ptr<Preset> parse(const std::string& text, const std::string& name)
    {
        auto p = std::make_shared<Preset>();
        p->name = name;
        p->load(text);
        return p;
    }

    // Runs the per-frame equations; the results are in fv[F_*].
    void runFrame(const Feed& f)
    {
        ff.set(fv, f);
        for (int i = 0; i < F_COUNT; ++i) fv[i] = base[i];   // the preset's numbers, then the equations. q1..q32 are left as last frame wrote them
        frame.run(fv);
        pf.set(pv, f);
        for (int i = 0; i < kQ; ++i) pv[pq[i]] = fv[fq[i]];
    }
    double F(int i) const { return fv.v[(size_t)i]; }

private:
    using Ini = std::map<std::string, std::string>;

    static double num(const std::string& s)                 // by hand: atof would follow the locale
    {
        size_t i = 0;
        while (i < s.size() && std::isspace((unsigned char)s[i])) ++i;
        bool neg = false;
        if (i < s.size() && (s[i] == '-' || s[i] == '+')) neg = s[i++] == '-';
        double v = 0, sc = 1; bool dot = false;
        for (; i < s.size() && (std::isdigit((unsigned char)s[i]) || (s[i] == '.' && !dot)); ++i)
        {
            if (s[i] == '.') dot = true;
            else if (dot) { sc *= 0.1; v += (s[i] - '0') * sc; }
            else v = v * 10 + (s[i] - '0');
        }
        if (v > 1.0e9) v = 1.0e9;
        return neg ? -v : v;
    }
    static double get(const Ini& m, const std::string& k, double d)
    {
        auto it = m.find(k);
        return it == m.end() ? d : num(it->second);
    }
    static std::string code(const Ini& m, const std::string& prefix)      // prefix1=, prefix2=, ... joined
    {
        std::string s;
        for (int i = 1, miss = 0; i < 2000 && miss < 8; ++i)
        {
            auto it = m.find(prefix + std::to_string(i));
            if (it == m.end()) { ++miss; continue; }
            miss = 0; s += it->second; s += '\n';
        }
        return s;
    }
    static std::string nth(const char* n, int i) { return n + std::to_string(i + 1); }

    void load(const std::string& text)
    {
        Ini m;
        for (size_t a = 0; a < text.size();)
        {
            size_t b = text.find('\n', a);
            if (b == std::string::npos) b = text.size();
            std::string line = text.substr(a, b - a);
            a = b + 1;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const size_t e = line.find('=');
            if (e == std::string::npos || e == 0) continue;
            std::string k;
            for (char c : line.substr(0, e)) if (!std::isspace((unsigned char)c)) k += (char)std::tolower((unsigned char)c);
            if (m.size() < 20000) m.emplace(k, line.substr(e + 1));
        }
        shaderPreset = m.count("warp_1") || m.count("comp_1");
        loadFrame(m);
        for (int i = 0; i < 4; ++i) { loadWave(m, i); loadShape(m, i); }
    }

    void loadFrame(const Ini& m)
    {
        int i = 0;
#define X(n, k, d) base[i++] = get(m, k, d); fv.slot(#n);
        MC_FRAME_VARS(X)
#undef X
        warpSpeed = get(m, "fwarpanimspeed", 1); warpScale = std::max(0.01, get(m, "fwarpscale", 1));
        waveScale = get(m, "fwavescale", 1); waveSmooth = get(m, "fwavesmoothing", 0.75);
        modAlpha = get(m, "bmodwavealphabyvolume", 0) > 0;
        modStart = get(m, "fmodwavealphastart", 0.75); modEnd = get(m, "fmodwavealphaend", 0.95);
        shader = get(m, "fshader", 0);

        ff.bind(fv); pf.bind(pv);
        for (int q = 0; q < kQ; ++q) { fq[q] = fv.slot(nth("q", q)); pq[q] = pv.slot(nth("q", q)); }
        p_x = pv.slot("x"); p_y = pv.slot("y"); p_rad = pv.slot("rad"); p_ang = pv.slot("ang");
        static const char* pn[10] = { "zoom", "zoomexp", "rot", "warp", "cx", "cy", "dx", "dy", "sx", "sy" };
        for (int k = 0; k < 10; ++k) p_v[k] = pv.slot(pn[k]);
        init.compile(code(m, "per_frame_init_"), fv);
        frame.compile(code(m, "per_frame_"), fv);
        vertex.compile(code(m, "per_pixel_"), pv);
        skipped = init.skipped + frame.skipped + vertex.skipped;
        for (int k = 0; k < F_COUNT; ++k) fv[k] = base[k];
        ff.set(fv, Feed());
        init.run(fv);
        for (int q = 0; q < kQ; ++q) qInit[q] = fv[fq[q]];
    }

    void loadWave(const Ini& m, int w)
    {
        CustomWave& c = waves[w];
        const std::string k = "wavecode_" + std::to_string(w) + "_", c0 = "wave_" + std::to_string(w) + "_";
        c.on = get(m, k + "enabled", 0) > 0;
        if (!c.on) return;
        c.samples = (int)std::max(2.0, std::min(512.0, get(m, k + "samples", 512)));
        c.sep = (int)std::max(0.0, std::min(256.0, get(m, k + "sep", 0)));
        c.spectrum = get(m, k + "bspectrum", 0) > 0; c.dots = get(m, k + "busedots", 0) > 0;
        c.thick = get(m, k + "bdrawthick", 0) > 0; c.additive = get(m, k + "badditive", 0) > 0;
        c.scaling = get(m, k + "scaling", 1); c.smoothing = get(m, k + "smoothing", 0.5);
        c.r = get(m, k + "r", 1); c.g = get(m, k + "g", 1); c.b = get(m, k + "b", 1); c.a = get(m, k + "a", 1);
        c.ff.bind(c.fv); c.pf.bind(c.pv);
        for (int q = 0; q < kQ; ++q) { c.fq[q] = c.fv.slot(nth("q", q)); c.pq[q] = c.pv.slot(nth("q", q)); }
        for (int t = 0; t < kT; ++t) { c.ft[t] = c.fv.slot(nth("t", t)); c.pt[t] = c.pv.slot(nth("t", t)); }
        c.fr = c.fv.slot("r"); c.fg = c.fv.slot("g"); c.fb = c.fv.slot("b"); c.fa = c.fv.slot("a");
        c.ps = c.pv.slot("sample"); c.pv1 = c.pv.slot("value1"); c.pv2 = c.pv.slot("value2");
        c.px = c.pv.slot("x"); c.py = c.pv.slot("y");
        c.pr = c.pv.slot("r"); c.pg = c.pv.slot("g"); c.pb = c.pv.slot("b"); c.pa = c.pv.slot("a");
        c.init.compile(code(m, c0 + "init"), c.fv);
        c.frame.compile(code(m, c0 + "per_frame"), c.fv);
        c.point.compile(code(m, c0 + "per_point"), c.pv);
        skipped += c.init.skipped + c.frame.skipped + c.point.skipped;
        for (int q = 0; q < kQ; ++q) c.fv[c.fq[q]] = qInit[q];
        c.init.run(c.fv);
        for (int t = 0; t < kT; ++t) c.tInit[t] = c.fv[c.ft[t]];
    }

    void loadShape(const Ini& m, int s)
    {
        CustomShape& c = shapes[s];
        const std::string k = "shapecode_" + std::to_string(s) + "_", c0 = "shape_" + std::to_string(s) + "_";
        c.on = get(m, k + "enabled", 0) > 0;
        if (!c.on) return;
        c.instances = (int)std::max(1.0, std::min(1024.0, get(m, k + "num_inst", 1)));
        int j = 0;
#define X(n, d) c.base[j++] = get(m, k + #n, d); c.vars.slot(#n);
        MC_SHAPE_VARS(X)
#undef X
        c.base[S_thick] = get(m, k + "thickoutline", 0);
        c.feed.bind(c.vars);
        c.inst = c.vars.slot("instance");
        const int ni = c.vars.slot("num_inst");
        c.vars[ni] = c.instances;
        for (int q = 0; q < kQ; ++q) c.q[q] = c.vars.slot(nth("q", q));
        for (int t = 0; t < kT; ++t) c.t[t] = c.vars.slot(nth("t", t));
        c.init.compile(code(m, c0 + "init"), c.vars);
        c.frame.compile(code(m, c0 + "per_frame"), c.vars);
        skipped += c.init.skipped + c.frame.skipped;
        for (int q = 0; q < kQ; ++q) c.vars[c.q[q]] = qInit[q];
        c.init.run(c.vars);
        for (int t = 0; t < kT; ++t) c.tInit[t] = c.vars[c.t[t]];
    }
};

} // namespace mc
#endif
