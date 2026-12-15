// Offline picture test: plays a small drum-and-bass-line into the engine and writes frames as raw RGB.
//   render <out dir> <w> <h> [file.milk ...]     no files = every built-in trip, then the classic modes
// Also checks: no statement of ours fails to parse, pictures are neither black nor burnt out, and the time per frame.
#include "mc_classic.h"
#include "mc_presets.h"
#include "mc_studio.h"
#include "mc_screen.h"
#include <fstream>
#include <iterator>
using namespace mc;

static Tap tap; static Analysis au; static double at = 0; static uint32_t seed = 1;
static void sound(float dt)
{
    const int n = (int)(44100 * dt); std::vector<float> a((size_t)n), b((size_t)n);
    for (int i = 0; i < n; ++i, at += 1.0 / 44100)
    {
        const double beat = std::fmod(at, 0.5), half = std::fmod(at + 0.5, 1.0), hat = std::fmod(at, 0.25);
        seed = seed * 1664525u + 1013904223u; const float ns = (float)(int)seed / 2147483648.0f;
        const float kick = (float)(std::sin(2 * kPi * (45 * beat + 6 * (1 - std::exp(-beat * 30)))) * std::exp(-beat * 9));
        const float sn = ns * (float)std::exp(-half * 14) * 0.5f, hh = ns * (float)std::exp(-hat * 60) * 0.25f;
        const double f = std::fmod(at, 4.0) < 2 ? 110 : 82.4;
        const float pad = 0.22f * (float)(std::sin(2 * kPi * f * at) + 0.6 * std::sin(2 * kPi * f * 2.01 * at) + 0.5 * std::sin(2 * kPi * f * 3.02 * at) + 0.3 * std::sin(2 * kPi * f * 8 * at));
        a[(size_t)i] = 0.5f * (kick + sn + hh + pad); b[(size_t)i] = 0.5f * (kick + sn * 0.7f - hh + 0.22f * (float)std::sin(2 * kPi * f * 1.5 * at) + pad * 0.6f);
    }
    tap.push(a.data(), b.data(), n);
    au.update(tap, 1.0f, 44100, dt);
}
static void save(const std::string& p, const std::vector<uint32_t>& px)
{
    std::ofstream f(p, std::ios::binary);
    for (uint32_t c : px) { const char b[3] = { (char)(c >> 16), (char)(c >> 8), (char)c }; f.write(b, 3); }
}
static float mean(const std::vector<uint32_t>& px) { double s = 0; for (uint32_t c : px) s += (c >> 16 & 255) + (c >> 8 & 255) + (c & 255); return (float)(s / (double)px.size() / 765); }

int main(int argc, char** argv)
{
    const std::string out = argv[1]; const int w = std::atoi(argv[2]), h = std::atoi(argv[3]); int bad = 0;
    std::vector<std::pair<std::string, std::string>> all;
    for (int i = 4; i < argc; ++i) { std::ifstream f(argv[i], std::ios::binary); all.push_back({ argv[i], std::string(std::istreambuf_iterator<char>(f), {}) }); }
    const bool own = all.empty();
    if (own) for (const BuiltIn& b : kBuiltIns) all.push_back({ b.name, b.text });
    std::vector<uint32_t> px((size_t)(w * h)); const float dt = 1 / 30.0f; Look look; int n = 0;
    double worst = 0;
    for (auto& a : all)
    {
        Trip t; t.resize(w, h); auto p = Preset::parse(a.second, a.first); t.show(p, 0);
        double ms = 0; float lo = 1, hi = 0;
        for (int f = 0; f < 300; ++f)
        {
            sound(dt); const double t0 = nowSeconds(); t.render(au, look, dt, 20); t.compose(px.data(), look); ms += nowSeconds() - t0;
            if (f > 60) { const float m = mean(px); lo = std::min(lo, m); hi = std::max(hi, m); }
            char nm[64];
            if (f == 120 || f == 299) { std::snprintf(nm, sizeof nm, "/%02d_%d.rgb", n, f); save(out + nm, px); }
        }
        ms = ms / 300 * 1000; worst = std::max(worst, ms);
        const bool dull = own && (hi < 0.015f || lo > 0.75f || p->skipped); bad += dull;
        std::printf("%2d %-18.60s  %.2f ms  light %.3f..%.3f  skipped %d%s%s\n", n++, a.first.substr(a.first.find_last_of('/') + 1).c_str(), ms, lo, hi, p->skipped, p->shaderPreset ? "  (2.x)" : "", dull ? "  <-- BAD" : "");
    }
    if (own)
    {
        Classic c; for (int f = 0; f < 200; ++f) { sound(dt); c.update(au, 44100, dt, 1); c.print(px.data(), w, h, kFire, au, 44100, dt); }
        save(out + "/90_0.rgb", px);
        for (int l = 0; l < kNumLooks; ++l) { c.bars(px.data(), w, h, l, l & 1, true); char nm[64]; std::snprintf(nm, sizeof nm, "/91_%d.rgb", l); save(out + nm, px); }
        c.scope(px.data(), w, h, kGreen, au, 1); save(out + "/92_0.rgb", px);
        Show show; ShowKnobs sk; sk.fs = 44100; sk.dt = dt;
        auto bench = [&](int id, const char* name, auto&& fn) {
            std::fill(px.begin(), px.end(), 0u); show.reset(); double ms = 0;
            for (int f = 0; f < 90; ++f) { sound(dt); const double t0 = nowSeconds(); fn(); ms += nowSeconds() - t0; }
            char nm[64]; std::snprintf(nm, sizeof nm, "/94_%d.rgb", id); save(out + nm, px);
            ms = ms / 90 * 1000; int lit = 0;
            for (uint32_t c : px) if ((c & 0x00ffffff) > 0x181818) ++lit;
            const bool slow = ms > 12.0; const bool dark = lit < 200; bad += slow || dark;
            std::printf("   %-18s  %.2f ms  lit %d%s\n", name, ms, lit, (slow || dark) ? "  <-- BAD" : "");
        };
        bench(0, "Ring", [&] { show.ring(px.data(), w, h, au, sk); });
        bench(1, "Stars", [&] { show.stars(px.data(), w, h, au, sk); });
        bench(2, "City", [&] { show.city(px.data(), w, h, au, sk); });
        bench(3, "Flame", [&] { show.flame(px.data(), w, h, au, sk); });
        bench(4, "Figure", [&] { show.figure(px.data(), w, h, au, sk); });
        bench(5, "Dots", [&] { show.dots(px.data(), w, h, au, sk); });
        bench(6, "Halo", [&] { show.halo(px.data(), w, h, au, sk); });
        bench(7, "Plasma", [&] { show.plasma(px.data(), w, h, au, sk); });
        bench(8, "Rain", [&] { show.rain(px.data(), w, h, au, sk); });
        bench(9, "Coil", [&] { show.coil(px.data(), w, h, au, sk); });
        bench(10, "Bloom", [&] { show.bloom(px.data(), w, h, au, sk); });
        bench(11, "Warp", [&] { show.warp(px.data(), w, h, au, sk); });
        Studio studio;
        bench(12, "Aurora", [&] { studio.draw(Studio::Aurora, px.data(), w, h, au, sk, 0); });
        bench(13, "Strata", [&] { studio.draw(Studio::Strata, px.data(), w, h, au, sk, 0); });
        bench(14, "Iris", [&] { studio.draw(Studio::Iris, px.data(), w, h, au, sk, 0); });
        Trip t; t.resize(w, h); t.show(Preset::parse(kBuiltIns[0].text, ""), 0); int k = 0;
        for (int m = 0; m < 4; ++m) { look.mirror = m; look.hue = m * 70.0f; for (int f = 0; f < 90; ++f) { sound(dt); if (f == 10) t.show(Preset::parse(kBuiltIns[m * 4 + 2].text, ""), 1.5f); t.render(au, look, dt, 20); t.compose(px.data(), look); } char nm[64]; std::snprintf(nm, sizeof nm, "/93_%d.rgb", k++); save(out + nm, px); }
    }
    std::printf("slowest %.2f ms, %d bad\n", worst, bad);
    return bad ? 1 : 0;
}
