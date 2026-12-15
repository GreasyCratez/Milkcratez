// Milkcratez, by GreasyCratez: music visuals for the MPC's screen. It changes nothing in the sound.
//
//   track audio --> out, untouched (bit for bit)
//        `--------> Tap (a ring of samples) ~~> picture thread: analysis --> one picture
//
// Two threads:
//   process()       copies the block into the tap and notes the song position. Nothing else: no locks, no allocation.
//   picture thread  low priority. On the settings page it draws a small picture and posts it into the lamp grid in the
//                   left window (a skin cannot hold free pixels, so each lamp is a parameter). FULL SCREEN draws the
//                   same picture sharp, on the spare display layer, 15 to 60 frames a second, and gives way by itself:
//                   when a frame takes more than 45 % of its time slot it draws fewer pixels.
//
// FULL SCREEN is a key, not a setting: a project never opens with it on. Three taps anywhere end it.
// If this MPC has no spare display layer for us (mc_screen.h), the same key shows big bars in the page instead.
// SPDX-License-Identifier: MIT

#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "mc_classic.h"
#include "mc_library.h"
#include "mc_studio.h"
#include "mc_screen.h"

#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <thread>

#if defined(__linux__) && !defined(__wasm__)
  #include <pthread.h>
  #include <sched.h>
  #include <sys/resource.h>
  #include <sys/syscall.h>
#endif

using mpc::Param;

enum P                                                      // the order is saved in projects: append only
{
    kSens, kVisual, kPreset, kAuto, kBlend,                 // Sens is first: the MPC nudges parameter 0 on every load
    kSpeed, kMotion, kTrails, kWaveSize,
    kHue, kColour, kLight, kMirror,
    kLookP, kFall, kWidth, kPeaks,
    kOrder, kDetail, kRate, kFlip,
    kSettings,                                              // --- programs set everything above this line
    kNext = kSettings, kPrev, kFull, kTap,                  // keys
    kNow, kStatus,                                          // texts the plugin shows
    kBar0,                                                  // 19 bars, then their 19 caps
    kCell0 = kBar0 + 2 * mc::Classic::kThick,           // the left window: 16 x 10 lamps, appended
    kGridW = 16, kGridH = 10, kGrid = kGridW * kGridH,
    kStyle = kCell0 + kGrid, kFolder, kPrevFolder, kNextFolder,
    kNumParams
};

enum class Style { Trips, Signal, Shapes, Motion, Studio };
enum Visual {
#define MC_VISUAL(id, name, style) id,
#include "mc_visuals.inc"
#undef MC_VISUAL
    kNumVisuals
};
struct VisualInfo { const char* name; Style style; };
static constexpr VisualInfo visuals[] = {
#define MC_VISUAL(id, name, style) {#name, Style::style},
#include "mc_visuals.inc"
#undef MC_VISUAL
};

class Milkcratez : public mpc::Plugin
{
public:
    Milkcratez() : mpc::Plugin(makeInfo())
    {
        addParam(mpc::floatParam("sens", "Sens", -24, 24, 0, "dB", 1));
        std::vector<std::string> names;
        for (const auto& visual : visuals) names.emplace_back(visual.name);
        addParam(mpc::choiceParam("visual", "Visual", names));
        addParam(mpc::intParam("preset", "Preset", 1, mc::Library::limit, 1));
        addParam(mpc::choiceParam("auto", "Auto", { "Off", "8 s", "15 s", "30 s", "60 s", "4 bars", "8 bars", "16 bars", "On drops" }, 3));
        addParam(mpc::floatParam("blend", "Blend", 0, 10, 2.5f, "s", 1));
        addParam(mpc::floatParam("speed", "Speed", 25, 200, 100, "%", 0));
        addParam(mpc::floatParam("motion", "Motion", 0, 200, 100, "%", 0));
        addParam(mpc::floatParam("trails", "Trails", -100, 100, 0, "%", 0));
        addParam(mpc::floatParam("wave", "Wave", 0, 200, 100, "%", 0));
        addParam(mpc::floatParam("hue", "Hue", -180, 180, 0, "", 0));
        addParam(mpc::floatParam("color", "Color", 0, 200, 100, "%", 0));
        addParam(mpc::floatParam("light", "Light", 25, 200, 100, "%", 0));
        addParam(mpc::choiceParam("mirror", "Mirror", { "Off", "2 way", "4 way", "Kaleido" }));
        addParam(mpc::choiceParam("look", "Look", { "Classic", "Ice", "Fire", "Crate", "Mono", "Rainbow", "Dusk", "Tide" }));
        addParam(mpc::choiceParam("fall", "Fall", { "Slow", "Medium", "Fast" }, 1));
        addParam(mpc::choiceParam("width", "Width", { "Thick", "Thin" }));
        addParam(mpc::boolParam("peaks", "Peaks", true));
        addParam(mpc::choiceParam("order", "Order", { "In order", "Shuffle" }, 1));
        addParam(mpc::choiceParam("detail", "Detail", { "Low", "Medium", "High" }, 1));
        addParam(mpc::choiceParam("rate", "Frames", { "15", "20", "30", "60" }, 2));
        addParam(mpc::choiceParam("flip", "Screen", { "Normal", "Flipped" }));
        auto hidden = [this](Param p) { p.automatable = false; addParam(p); };
        hidden(mpc::boolParam("next", "Next", false));
        hidden(mpc::boolParam("prev", "Previous", false));
        hidden(mpc::boolParam("full", "Full Screen", false));
        hidden(mpc::boolParam("tap", "Tap", false));
        hidden(mpc::intParam("now", "Now Playing", 0, 1000, 0));
        hidden(mpc::intParam("status", "Status", 0, 1000, 0));
        for (int i = 0; i < 2 * mc::Classic::kThick; ++i)
        {
            const int b = i % mc::Classic::kThick + 1; const bool cap = i >= mc::Classic::kThick;
            char id[16], name[24];
            std::snprintf(id, sizeof id, "%s%02d", cap ? "cap" : "bar", b);
            std::snprintf(name, sizeof name, "%s %02d", cap ? "Cap" : "Bar", b);
            hidden(mpc::floatParam(id, name, 0, 1, 0, "", 2));
        }
        for (int i = 0; i < kGrid; ++i)
        {
            char id[24], name[24];
            std::snprintf(id, sizeof id, "g%03d", i);
            std::snprintf(name, sizeof name, "Cell %03d", i);
            hidden(mpc::floatParam(id, name, 0, 63, 0, "", 0));
        }
        hidden(mpc::choiceParam("style", "Style", {"Trips", "Signal", "Shapes", "Motion", "Studio"}));
        hidden(mpc::intParam("folder", "Trip Folder", 0, mc::Library::limit - 1, 0));
        hidden(mpc::boolParam("prevFolder", "Previous Folder", false));
        hidden(mpc::boolParam("nextFolder", "Next Folder", false));
        if (numParams() != kNumParams) mpc::log("Milkcratez: parameter count mismatch");
        addPrograms();

        own_ = (int)library_.entries.size() - mc::kNumBuiltIns;
        now_ = library_.entries.front().name;
        if (own_ > 0) { char b[32]; std::snprintf(b, sizeof b, "%d of yours", own_); status_ = b; }
        else status_ = "Ready";
        std::fill(lastCell_, lastCell_ + kGrid, -1);
        loadedAt_.store(nowMs());
        thread_ = std::thread([this] { pictures(); });
    }

    ~Milkcratez() override
    {
        { std::lock_guard<std::mutex> l(sleep_); stop_.store(true); }
        wake_.notify_all();
        if (thread_.joinable()) thread_.join();
    }

    void prepare(double sampleRate, int) override { rate_.store((float)sampleRate); }
    void reset() override { loadedAt_.store(nowMs()); }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        const float* l = ctx.numInputs > 0 ? ctx.inputs[0] : nullptr;
        if (l == nullptr) return;
        const float* r = ctx.numInputs > 1 && ctx.inputs[1] != nullptr ? ctx.inputs[1] : l;
        tap_.push(l, r, n);
        const mpc::Transport& t = ctx.transport;
        const bool running = t.playing && t.ppqValid;
        playing_.store(running, std::memory_order_relaxed);
        if (running) beats_.store((float)(t.ppqPos * t.timeSigDenominator / 4.0 / std::max(1, t.timeSigNumerator)), std::memory_order_relaxed);
        if (t.tempoValid) bpm_.store((float)t.bpm, std::memory_order_relaxed);
        for (int c = 0; c < ctx.numOutputs; ++c)
        {
            const float* s = c == 0 ? l : r;
            if (ctx.outputs[c] != nullptr && ctx.outputs[c] != s) std::memcpy(ctx.outputs[c], s, sizeof(float) * (size_t)n);
        }
    }

    void parameterChanged(int i, float v) override
    {
        if (i == kFull && (v >= 0.5f) != wantFull_.exchange(v >= 0.5f)) { if (v >= 0.5f) askedAt_.store(nowMs()); }
        if (i == kTap && (v >= 0.5f) != tapWas_.exchange(v >= 0.5f)) pageTaps_.fetch_add(1);
    }

    // Old chunks contain a single 1. New chunks also remember an imported file by relative path.
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        out.push_back(2);
        const auto& file = library_.entries[tripOf(getInt(kPreset))].relative;
        out.insert(out.end(), file.begin(), file.end());
    }
    void loadExtraState(const uint8_t* data, size_t size) override
    {
        loadedAt_.store(nowMs());
        if (size > 1 && data[0] == 2)
        {
            const std::string file((const char*)data + 1, size - 1);
            if (library_.entries[tripOf(getInt(kPreset))].relative == file) return;
            for (size_t i = 0; i < library_.entries.size(); ++i)
                if (library_.entries[i].relative == file) { set(kPreset, (float)(i + 1)); break; }
        }
    }

    bool formatValue(int i, float v, std::string& out) override
    {
        char b[32];
        if (i == kPreset) { out = library_.entries[(size_t)tripOf((int)std::lround(v))].name; return true; }
        if (i == kNow || i == kStatus) { std::lock_guard<std::mutex> l(text_); out = i == kNow ? now_ : status_; return true; }
        if (i == kFolder) { out = library_.folders[std::clamp((int)std::lround(v), 0, (int)library_.folders.size()-1)].name; return true; }
        if ((i >= kNext && i <= kTap) || (i >= kBar0 && i < kStyle) || i >= kPrevFolder) { out.clear(); return true; }
        if (i == kHue) { std::snprintf(b, sizeof b, "%+d\xC2\xB0", (int)std::lround(v)); out = v > -0.5f && v < 0.5f ? "0\xC2\xB0" : b; return true; }
        if (i == kTrails) { const int t = (int)std::lround(v); if (t == 0) out = "0 %"; else { std::snprintf(b, sizeof b, "%+d %%", t); out = b; } return true; }
        if (i == kSens) { std::snprintf(b, sizeof b, "%+.1f dB", (double)v); out = std::fabs(v) < 0.05f ? "0.0 dB" : b; return true; }
        if (i == kBlend) { std::snprintf(b, sizeof b, "%.1f s", (double)v); out = v < 0.05f ? "Cut" : b; return true; }
        if (param(i).unit == "%") { std::snprintf(b, sizeof b, "%d %%", (int)std::lround(v)); out = b; return true; }
        return false;
    }

private:

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Milkcratez"; i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('M', 'l', 'k', 'z');        // == "uid" in plugin.json
        i.version = 300; i.isInstrument = false; i.numInputs = 2; i.numOutputs = 2; i.tailSamples = 1;
        return i;
    }
    static int64_t nowMs() { return (int64_t)(mc::nowSeconds() * 1000.0); }

    void addPrograms()
    {
        std::vector<float> d;
        for (int i = 0; i < kSettings; ++i) d.push_back(param(i).def);
        auto add = [&](const char* n, std::initializer_list<std::pair<int, float>> set)
        { std::vector<float> v = d; for (const auto& s : set) v[(size_t)s.first] = s.second; addProgram(n, v); };
        add("All Night Trip", {});
        add("Slow Burn", { { kAuto, 4 }, { kBlend, 8 }, { kSpeed, 50 }, { kTrails, 30 } });
        add("Kaleido Club", { { kMirror, 3 }, { kAuto, 6 }, { kBlend, 1 }, { kColour, 125 } });
        add("Drop Cuts", { { kAuto, 8 }, { kBlend, 0 }, { kMotion, 140 } });
        add("Classic Bars", { { kVisual, kBars } });
        add("Crate Bars", { { kVisual, kBars }, { kLookP, 3 }, { kWidth, 1 }, { kFall, 0 } });
        add("Ice Scope", { { kVisual, kScope }, { kLookP, 1 } });
        add("Voice Print", { { kVisual, kPrintV }, { kLookP, 2 } });
        add("Ring Light", { { kVisual, kRing } });
        add("Star Tunnel", { { kVisual, kStars }, { kLookP, 1 }, { kTrails, 35 } });
        add("Tower City", { { kVisual, kCity }, { kLookP, 2 } });
        add("Campfire", { { kVisual, kFlame }, { kLookP, 2 }, { kTrails, 20 } });
        add("Phase Scope", { { kVisual, kFigure }, { kMotion, 40 } });
        add("Lamp Grid", { { kVisual, kDots }, { kLookP, 5 }, { kTrails, 25 } });
        add("Rose Halo", { { kVisual, kHalo }, { kMirror, 2 }, { kTrails, 20 } });
        add("Slow Melt", { { kVisual, kPlasma }, { kLookP, 1 }, { kMotion, 60 } });
        add("Night Rain", { { kVisual, kRain }, { kLookP, 1 }, { kTrails, 30 } });
        add("Helix", { { kVisual, kCoil }, { kMotion, 70 }, { kWaveSize, 130 } });
        add("Lamp Bloom", { { kVisual, kBloom }, { kLookP, 5 }, { kTrails, 35 } });
        add("Raster", { { kVisual, kWarp }, { kWaveSize, 150 }, { kLookP, 2 } });
        add("Polar Lights", {{kVisual, kAurora}, {kTrails, 40}});
        add("Paper Mountains", {{kVisual, kStrata}, {kMotion, 75}});
        add("Aperture", {{kVisual, kIris}, {kSpeed, 70}});
        add("Tidal Halo", {{kVisual, kHalo}, {kLookP, mc::kTide}, {kMirror, 2}});
        add("Dusk Skyline", {{kVisual, kCity}, {kLookP, mc::kDusk}, {kWidth, 1}});
    }

    int tripOf(int knob) const { return (std::max(1, knob) - 1) % (int)library_.entries.size(); }

    // ===== picture thread ============================================================================================
    void put(int i, float plain) { set(i, plain); notifyHostParameterChanged(i); }

    void say(int i, const std::string& s)                   // a new text: move the value, so the MPC reads the text again
    {
        { std::lock_guard<std::mutex> l(text_); std::string& t = i == kNow ? now_ : status_; if (t == s) return; t = s; }
        put(i, (float)((getInt(i) + 1) % 1001));
    }

    void title()                                        // the green line: a trip's name, or which other picture is up
    {
        const int v = getInt(kVisual);
        say(kNow, v == kTrip ? library_.entries[index_].name : visuals[v].name);
    }

    void pause(double seconds)
    {
        std::unique_lock<std::mutex> l(sleep_);
        wake_.wait_for(l, std::chrono::duration<double>(seconds), [this] { return stop_.load(); });
    }

    void bePolite()                                         // the sound always goes first
    {
#if defined(__linux__) && !defined(__wasm__)
        sched_param p{};
        pthread_setschedparam(pthread_self(), SCHED_OTHER, &p);       // a thread inherits: never run at audio priority
        setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
#endif
    }

    void pictures()
    {
        mpc::ScopedDenormalsOff fast;
        bePolite();
        pause(0.3);
        double last = mc::nowSeconds();
        lastKnob_ = getInt(kPreset); index_ = tripOf(lastKnob_);
        while (!stop_.load())
        {
            const double start = mc::nowSeconds();
            const float dt = (float)std::max(0.001, std::min(0.2, start - last));
            last = start;
            keys();
            title();
            fullKey();
            const int vis = getInt(kVisual);
            if (vis == kTrip && !trip_) { trip_.reset(new mc::Trip); trip_->show(loadTrip(index_), 0); }
            if (vis != lastVis_)
            {
                if (lastVis_ >= 0 || vis != kTrip)
                    if (getInt(kStyle) != (int)visuals[vis].style) put(kStyle, (float)visuals[vis].style);
                lastVis_ = vis; show_.reset();
                std::fill(pagePx_.begin(), pagePx_.end(), 0u);
                std::fill(pixels_.begin(), pixels_.end(), 0u);
                std::fill(lastCell_, lastCell_ + kGrid, -1);
            }
            audio_.update(tap_, std::pow(10.0f, get(kSens) / 20.0f), rate_.load(), dt);
            classic_.update(audio_, rate_.load(), dt, getInt(kFall));
            choose(dt);
            if (screen_.isOpen())
            {
                draw(dt);
                static const float fps[4] = { 15, 20, 30, 60 };
                const double slot = 1.0 / fps[getInt(kRate)], used = mc::nowSeconds() - start;
                giveWay(used, slot);
                // Look at the touch screen a hundred times a second, also between frames: a tap can be very short.
                for (;;)
                {
                    if (screen_.leaving()) { leave(); break; }
                    const double left = slot - (mc::nowSeconds() - start);
                    if (left <= 0.0005 || stop_.load()) break;
                    pause(std::min(left, 0.01));
                }
                if (used > slot) pause(0.002);              // never a busy loop, whatever happens
            }
            else
            {
                if (!pageFull_) windowPicture(dt);
                panelBars();
                pause(pageFull_ ? 0.033 : 0.07);
            }
        }
        if (screen_.isOpen()) leave(false);
    }

    void keys()
    {
        const int knob = getInt(kPreset);
        if (knob != lastKnob_)
        {
            lastKnob_ = knob;
            if (tripOf(knob) != index_) go(tripOf(knob), std::min(1.0f, get(kBlend)), false);
        }
        const int folder = library_.entries[index_].folder;
        if (getInt(kFolder) != folder) put(kFolder, (float)folder);
        for (int k : {kPrevFolder, kNextFolder, kPrev, kNext})
        {
            if (!getBool(k)) continue;
            put(k, 0);
            const int bank = library_.entries[index_].folder;
            const auto& group = library_.folders[bank];
            if (k == kPrevFolder || k == kNextFolder)
            {
                const int n = (int)library_.folders.size();
                const int next = (bank + n + (k == kNextFolder ? 1 : -1)) % n;
                if (getInt(kVisual) != kTrip) put(kVisual, kTrip);
                go(library_.folders[next].first, get(kBlend) * 0.4f);
            }
            else go(k == kNext ? nextIndex() : group.first + (index_ - group.first + group.count - 1) % group.count,
                    get(kBlend) * 0.4f);
        }
    }
    int nextIndex()
    {
        const auto& group = library_.folders[library_.entries[index_].folder];
        const int n = group.count;
        if (n < 2 || getInt(kOrder) == 0) return group.first + (index_ - group.first + 1) % n;
        if (bag_.empty())                                   // shuffle: everything once before anything twice
        {
            for (int i = group.first; i < group.first + n; ++i) if (i != index_) bag_.push_back(i);
            for (size_t i = bag_.size() - 1; i > 0; --i) std::swap(bag_[i], bag_[mc::Code::rnd() % (i + 1)]);
        }
        const int i = bag_.back(); bag_.pop_back();
        return i;
    }
    void go(int i, float blend, bool report = true)
    {
        const int folder = library_.entries[i].folder;
        if (folder != library_.entries[index_].folder) bag_.clear();
        if (getInt(kFolder) != folder) put(kFolder, (float)folder);
        if (report)
        {
            lastKnob_ = i + 1;
            if (getInt(kPreset) != lastKnob_) put(kPreset, (float)lastKnob_);
        }
        index_ = i; since_ = 0; barMark_ = -1;
        title();
        if (trip_) trip_->show(loadTrip(i), blend);
    }
    std::shared_ptr<mc::Preset> loadTrip(int i)
    {
        std::string text = library_.text(i);
        if (text.empty()) text = mc::kBuiltIns[0].text;
        return mc::Preset::parse(text, library_.entries[i].name);
    }

    void choose(float dt)                                   // Auto: the next trip, by the clock, the bar or the drop
    {
        static const float seconds[5] = { 1.0e9f, 8, 15, 30, 60 };
        static const int bars[8] = { 0, 0, 0, 0, 0, 4, 8, 16 };
        const int a = getInt(kAuto);
        since_ += dt;
        if (getInt(kVisual) != kTrip || a == 0) { barMark_ = -1; return; }
        if (a <= 4) { if (since_ >= seconds[a]) go(nextIndex(), get(kBlend)); return; }
        if (a < 8)
        {
            if (playing_.load())
            {
                const int mark = (int)std::floor(beats_.load() / (float)bars[a]);
                if (barMark_ >= 0 && mark != barMark_ && since_ > 0.5f) go(nextIndex(), get(kBlend));
                barMark_ = mark;
            }
            else if (since_ >= (float)bars[a] * 240.0f / std::max(40.0f, bpm_.load())) go(nextIndex(), get(kBlend));
            return;
        }
        if (since_ > 6.0f && audio_.bass > 1.9f && audio_.bass > 1.35f * audio_.bassAtt) go(nextIndex(), std::min(0.6f, get(kBlend)));
    }

    // ----- full screen -----
    static std::atomic<const void*>& owner() { static std::atomic<const void*> o{ nullptr }; return o; }

    void fullKey()
    {
        const bool want = wantFull_.load();
        if (screen_.isOpen())
        {
            // Normally FullScreen reads the touch screen itself. Where it cannot, the taps reach the sheet below us.
            const int taps = pageTaps_.load();
            bool out = !want;
            for (; seenTaps_ != taps; ++seenTaps_) if (!screen_.tapsWork() && pageCount_.tap(mc::nowSeconds())) out = true;
            if (out) leave();
            return;
        }
        if (pageFull_)
        {
            const int taps = pageTaps_.load();
            bool out = !want || loadedAt_.load() > askedAt_.load() + 5;
            for (; seenTaps_ != taps; ++seenTaps_) if (pageCount_.tap(mc::nowSeconds())) out = true;
            if (out) { pageFull_ = false; seenTaps_ = taps; put(kFull, 0); sayIdle(); }
            return;
        }
        if (!want || nowMs() - askedAt_.load() < 60) return;
        if (loadedAt_.load() >= askedAt_.load() - 5) { put(kFull, 0); return; }        // a project load, not a finger
        const void* none = nullptr;
        if (!owner().compare_exchange_strong(none, this)) { say(kStatus, "Another one is on"); put(kFull, 0); return; }
        size(w_, h_, getInt(kDetail));
        seenTaps_ = pageTaps_.load(); pageCount_.reset();
        if (screen_.open(w_, h_))
        {
            if (!trip_) { trip_.reset(new mc::Trip); trip_->show(loadTrip(index_), 0); }
            trip_->resize(w_, h_);
            drop_ = 0; slow_ = fastFor_ = 0;
            since_ = 0; barMark_ = -1;
            say(kStatus, "On");
        }
        else
        {
            owner().store(nullptr);
            pageFull_ = true;
            say(kStatus, screen_.why());
        }
    }
    void leave(bool tell = true)
    {
        screen_.close();
        pixels_.clear();
        owner().store(nullptr);
        if (tell) { put(kFull, 0); sayIdle(); }
    }
    void sayIdle()
    {
        if (own_ > 0) { char b[32]; std::snprintf(b, sizeof b, "%d of yours", own_); say(kStatus, b); }
        else say(kStatus, "Ready");
    }
    static void size(int& w, int& h, int detail)
    {
        static const int s[3][2] = { { 320, 200 }, { 480, 300 }, { 640, 400 } };
        detail = std::max(0, std::min(2, detail)); w = s[detail][0]; h = s[detail][1];
    }
    void giveWay(double used, double slot)
    {
        if (used > 0.45 * slot) { slow_ += 1; fastFor_ = 0; } else { slow_ = std::max(0.0f, slow_ - 0.5f); if (used < 0.12 * slot) fastFor_ += (float)slot; else fastFor_ = 0; }
        if (slow_ > 12 && getInt(kDetail) - drop_ > 0) { ++drop_; slow_ = 0; }
        else if (fastFor_ > 20 && drop_ > 0) { --drop_; fastFor_ = 0; }
    }
    void draw(float dt)
    {
        int w, h;
        size(w, h, getInt(kDetail) - drop_);
        if (w != w_ || h != h_)
        {
            w_ = w; h_ = h;
            if (trip_) trip_->resize(w, h);
            screen_.resize(w, h);
        }
        if ((int)pixels_.size() != w * h) pixels_.assign((size_t)(w * h), 0u);
        paint(pixels_.data(), w, h, dt);
        screen_.show(pixels_.data(), w, h, getInt(kFlip) == 1);
    }

    void windowPicture(float dt)
    {
        constexpr int W = kGridW * 10, H = kGridH * 10;
        if ((int)pagePx_.size() != W * H) pagePx_.assign((size_t)(W * H), 0u);
        if (getInt(kVisual) == kTrip && trip_) trip_->resize(W, H);
        paint(pagePx_.data(), W, H, dt);
        pushCells(pagePx_.data(), W, H);
    }

    static int lampFrame(int r, int g, int b)
    {
        const int mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
        if (mx < 16) return 0;
        int level = (mx * 8) / 256; if (level < 1) level = 1; if (level > 7) level = 7;
        int hue = 7;
        if (mx - mn >= 24)
        {
            if (r >= g && r >= b)
            {
                if (g > r * 2 / 3 && b < g) hue = 2;
                else if (g > b + 36 && g > r / 4) hue = 1;
                else if (b > g + 28) hue = 6;
                else hue = 0;
            }
            else if (g >= r && g >= b) hue = (b > r + 28 && b > g / 4) ? 4 : 3;
            else hue = (r > g + 28) ? 6 : 5;
        }
        return hue * 8 + level;
    }

    void pushCells(const uint32_t* px, int w, int h)
    {
        int want[kGrid];
        const int cw = std::max(1, w / kGridW), chh = std::max(1, h / kGridH);
        for (int gy = 0; gy < kGridH; ++gy)
            for (int gx = 0; gx < kGridW; ++gx)
            {
                int r = 0, g = 0, b = 0, n = 0;
                const int x0 = gx * cw, y0 = gy * chh;
                for (int y = y0; y < y0 + chh && y < h; ++y)
                    for (int x = x0; x < x0 + cw && x < w; ++x)
                    {
                        const uint32_t p = px[y * w + x];
                        r += (int)((p >> 16) & 255); g += (int)((p >> 8) & 255); b += (int)(p & 255); ++n;
                    }
                want[gy * kGridW + gx] = n ? lampFrame(r / n, g / n, b / n) : 0;
            }
        int idx[kGrid], nch = 0;
        for (int i = 0; i < kGrid; ++i) if (want[i] != lastCell_[i]) idx[nch++] = i;
        const int send = nch < 36 ? nch : 36;
        if (send < nch)
            std::partial_sort(idx, idx + send, idx + nch, [&](int a, int c) {
                return std::abs(want[a] - lastCell_[a]) > std::abs(want[c] - lastCell_[c]);
            });
        for (int i = 0; i < send; ++i) { const int c = idx[i]; lastCell_[c] = want[c]; put(kCell0 + c, (float)want[c]); }
    }

    void paint(uint32_t* o, int w, int h, float dt)
    {
        mc::ShowKnobs sk;
        sk.look = getInt(kLookP); sk.mirror = getInt(kMirror); sk.fall = getInt(kFall);
        sk.thin = getInt(kWidth) == 1; sk.peaks = getBool(kPeaks);
        sk.speed = get(kSpeed) * 0.01f; sk.motion = get(kMotion) * 0.01f; sk.trails = get(kTrails) * 0.01f; sk.wave = get(kWaveSize) * 0.01f;
        sk.colour = get(kColour) * 0.01f; sk.light = get(kLight) * 0.01f;
        sk.dt = dt; sk.fs = rate_.load();
        switch (getInt(kVisual))
        {
            case kBars:  classic_.bars(o, w, h, sk.look, sk.thin, sk.peaks); break;
            case kScope: classic_.scope(o, w, h, sk.look, audio_, sk.wave); break;
            case kPrintV: classic_.print(o, w, h, sk.look, audio_, sk.fs, dt * sk.speed); break;
            case kRing:  show_.ring(o, w, h, audio_, sk); break;
            case kStars: show_.stars(o, w, h, audio_, sk); break;
            case kCity:  show_.city(o, w, h, audio_, sk); break;
            case kFlame: show_.flame(o, w, h, audio_, sk); break;
            case kFigure: show_.figure(o, w, h, audio_, sk); break;
            case kDots:  show_.dots(o, w, h, audio_, sk); break;
            case kHalo:  show_.halo(o, w, h, audio_, sk); break;
            case kPlasma: show_.plasma(o, w, h, audio_, sk); break;
            case kRain:  show_.rain(o, w, h, audio_, sk); break;
            case kCoil:  show_.coil(o, w, h, audio_, sk); break;
            case kBloom: show_.bloom(o, w, h, audio_, sk); break;
            case kWarp:  show_.warp(o, w, h, audio_, sk); break;
            case kAurora: studio_.draw(mc::Studio::Aurora, o, w, h, audio_, sk, get(kHue)); break;
            case kStrata: studio_.draw(mc::Studio::Strata, o, w, h, audio_, sk, get(kHue)); break;
            case kIris:   studio_.draw(mc::Studio::Iris, o, w, h, audio_, sk, get(kHue)); break;
            default:
                if (!trip_) break;
                mc::Look l;
                l.speed = sk.speed; l.motion = sk.motion; l.trails = sk.trails; l.wave = sk.wave;
                l.hue = get(kHue); l.colour = sk.colour; l.light = sk.light; l.mirror = sk.mirror;
                trip_->render(audio_, l, dt, 30.0f);
                trip_->compose(o, l);
                break;
        }
    }

    void panelBars()                                        // the small display on the settings page
    {
        for (int i = 0; i < mc::Classic::kThick; ++i)
        {
            const float v[2] = { std::round(classic_.thick[i] * 16.0f) / 16.0f, getBool(kPeaks) ? std::round(classic_.thickPeak[i] * 16.0f) / 16.0f : 0.0f };
            for (int k = 0; k < 2; ++k)
            {
                const int p = kBar0 + k * mc::Classic::kThick + i;
                if (std::fabs(getNormalised(p) - v[k]) > 0.01f) put(p, v[k]);
            }
        }
    }

    mc::Tap tap_;
    std::atomic<float> rate_{ 44100.0f }, beats_{ 0.0f }, bpm_{ 120.0f };       // beats_ = position in bars
    std::atomic<bool> playing_{ false }, stop_{ false }, wantFull_{ false }, tapWas_{ false };
    std::atomic<int64_t> askedAt_{ 0 }, loadedAt_{ 0 };
    std::atomic<int> pageTaps_{ 0 };
    const mc::Library library_{mpc::contentPath("Presets")};
    std::mutex text_, sleep_;
    std::condition_variable wake_;
    std::string now_, status_;
    int own_ = 0;
    int lastCell_[kGrid];

    // picture thread only
    mc::Analysis audio_;
    mc::Classic classic_;
    mc::Show show_;
    mc::Studio studio_;
    mc::FullScreen screen_;
    std::unique_ptr<mc::Trip> trip_;
    std::vector<uint32_t> pixels_, pagePx_;
    std::vector<int> bag_;
    mc::TapCount pageCount_;
    int index_ = 0, lastKnob_ = 1, barMark_ = -1, seenTaps_ = 0, w_ = 480, h_ = 300, drop_ = 0, lastVis_ = -1;
    float since_ = 0, slow_ = 0, fastFor_ = 0;
    bool pageFull_ = false;
    std::thread thread_;                                    // last: everything it uses exists before it starts
};

GC_PLUGIN_ENTRY(Milkcratez)
