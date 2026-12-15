// mc_screen.h - the whole display, for as long as the player wants it.
//
// On the MPC. Skins cannot draw free pictures, so full screen uses the display controller directly. The MPC app draws on
// one layer ("plane") of that chip; the chip has more. We put a small picture on a spare layer above the app's and let
// the chip stretch it to the panel. Nothing of the app's own picture is touched, so when our layer goes away its screen is
// simply there again, up to date. No system file is changed and no other process is involved.
//   * The layer is set once. After that we only write pixels into its memory: no display call per frame, so the app's own
//     drawing is never made to wait for us.
//   * Only the app may set layers, so we borrow its open display handle (we live in its process). If it has none we can
//     find, or there is no spare layer, open() says no and the plugin shows its big bars in the page instead.
//   * While we are up, the touch screen is read by us alone (EVIOCGRAB): taps cannot press things hidden below. We
//     only take and return it while no finger is down, so the app never sees half a touch. The kernel gives both back
//     by itself when the handles close, whatever happens to us.
//   * Three taps in a row end it.
//
// On a Windows desktop build (MPC_DESKTOP_EDITOR) it is a borderless window; three clicks or Esc end it.
// SPDX-License-Identifier: MIT
#ifndef MC_SCREEN_H
#define MC_SCREEN_H

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace mc {

inline double nowSeconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

class TapCount                                              // three taps, each within 0.7 s of the one before
{
public:
    void reset() { n_ = 0; }
    bool tap(double t) { n_ = (t - last_ < 0.7) ? n_ + 1 : 1; last_ = t; if (n_ < 3) return false; n_ = 0; return true; }
private:
    int n_ = 0; double last_ = -10.0;
};

} // namespace mc

#if defined(__linux__) && !defined(__wasm__) && (defined(__arm__) || defined(__aarch64__) || defined(MC_SCREEN_TEST))

#include <cerrno>
#include <dirent.h>
#include <drm/drm.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_mode.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace mc {

class FullScreen
{
public:
    ~FullScreen() { close(); }
    bool isOpen() const { return plane_ != 0; }
    const char* why() const { return why_; }

    // w x h: the size of the pictures show() will get (landscape).
    bool open(int w, int h)
    {
        close();
        why_ = "No display";
        if (!findDisplay()) { close(); return false; }
        why_ = "No spare layer";
        tall_ = modeH_ > modeW_;                            // the panel is mounted on its side, like a phone's
        if (!place(tall_ ? h : w, tall_ ? w : h) && !place(modeW_, modeH_)) { close(); return false; }
        openTouch();
        taps_.reset(); exit_ = false; wasDown_ = true;      // the finger that pressed FULL SCREEN does not count
        checkAt_ = nowSeconds() + 1.0;
        why_ = "On";
        return true;
    }

    // Pictures of another size from now on. The layer stays up: only the memory behind it is exchanged, no flash.
    void resize(int w, int h)
    {
        const int nw = tall_ ? h : w, nh = tall_ ? w : h;
        if (!plane_ || (bufW_ == modeW_ && bufH_ == modeH_) || (bufW_ == nw && bufH_ == nh)) return;
        const Buffer old = take();
        if (makeBuffer(nw, nh) && put(plane_)) { const Buffer now = take(); give(old); freeBuffer(); give(now); return; }
        freeBuffer(); give(old);                            // refused: keep the old one, show() fits the picture to it
    }

    void show(const uint32_t* px, int w, int h, bool flip)
    {
        if (!plane_) return;
        const int W = bufW_, H = bufH_;                     // the layer's own size
        const int sw = tall_ ? h : w, sh = tall_ ? w : h;   // ours, turned to match
        turned_.resize((size_t)(sw * sh));
        if (!tall_) { for (int i = 0; i < w * h; ++i) turned_[(size_t)(flip ? w * h - 1 - i : i)] = px[i]; }
        else
            for (int by = 0; by < h; by += 16)              // in strips: a whole column at a time would miss the cache
                for (int x = 0; x < w; ++x)
                {
                    uint32_t* d = &turned_[(size_t)((flip ? x : w - 1 - x) * sw)];
                    for (int y = by; y < std::min(h, by + 16); ++y) d[flip ? sw - 1 - y : y] = px[y * w + x];
                }
        if (sw == W && sh == H)
        {
            for (int y = 0; y < H; ++y) std::memcpy(map_ + (size_t)y * pitch_, &turned_[(size_t)(y * W)], (size_t)W * 4);
            return;
        }
        row_.resize((size_t)W);                             // no hardware stretch here: nearest pixel, whole rows at once
        int done = -1;
        for (int y = 0; y < H; ++y)
        {
            const int sy = y * sh / H;
            if (sy != done) { const uint32_t* s = &turned_[(size_t)(sy * sw)]; for (int x = 0; x < W; ++x) row_[(size_t)x] = s[x * sw / W]; done = sy; }
            std::memcpy(map_ + (size_t)y * pitch_, row_.data(), (size_t)W * 4);
        }
    }

    // Reads the touch screen; true once the player has tapped three times and lifted the finger.
    bool leaving()
    {
        if (!plane_) return false;
        const double t = nowSeconds();
        if (touch_ >= 0)
        {
            input_event e[64]; ssize_t n;
            while ((n = ::read(touch_, e, sizeof e)) > 0) {}
            const bool down = fingerDown();
            if (!grabbed_ && !down) grabbed_ = ::ioctl(touch_, EVIOCGRAB, 1) == 0;
            if (down && !wasDown_ && taps_.tap(t)) exit_ = true;
            wasDown_ = down;
            if (exit_ && !down) return true;
        }
        if (t > checkAt_)                                   // did the app re-arrange the display under us?
        {
            checkAt_ = t + 1.0;
            drm_mode_get_plane p{}; p.plane_id = plane_;
            if (io(look_, DRM_IOCTL_MODE_GETPLANE, &p) == 0 && p.fb_id != fb_ && !put(plane_)) return true;
        }
        return false;
    }
    bool tapsWork() const { return touch_ >= 0 && grabbed_; }

    void close()
    {
        if (plane_) { drm_mode_set_plane s{}; s.plane_id = plane_; s.crtc_id = crtc_; io(app_, DRM_IOCTL_MODE_SETPLANE, &s); plane_ = 0; }
        freeBuffer();
        if (touch_ >= 0)
        {
            for (int i = 0; i < 100 && grabbed_ && fingerDown(); ++i) ::usleep(10000);
            ::close(touch_); touch_ = -1; grabbed_ = false;
        }
        if (app_ >= 0) { ::close(app_); app_ = -1; }
        if (look_ >= 0) { ::close(look_); look_ = -1; }
    }

private:
    static int io(int fd, unsigned long req, void* a)
    {
        int r;
        do r = ::ioctl(fd, req, a); while (r == -1 && (errno == EINTR || errno == EAGAIN));
        return r;
    }

    bool findDisplay()
    {
        // Our own handle, for looking only: asking for the full list of layers is a per-handle setting, and the app's
        // handle must stay as the app set it up.
        char card[64] = "";
        for (int n = 0; n < 4 && look_ < 0; ++n)
        {
            std::snprintf(card, sizeof card, "/dev/dri/card%d", n);
            const int fd = ::open(card, O_RDWR | O_CLOEXEC);
            if (fd < 0) continue;
            drm_set_client_cap cap{}; cap.capability = DRM_CLIENT_CAP_UNIVERSAL_PLANES; cap.value = 1;
            io(fd, DRM_IOCTL_SET_CLIENT_CAP, &cap);
            if (listPlanes(fd)) look_ = fd; else ::close(fd);
        }
        if (look_ < 0) return false;

        drm_mode_crtc c{}; c.crtc_id = crtc_;
        if (io(look_, DRM_IOCTL_MODE_GETCRTC, &c) || !c.mode_valid) return false;
        modeW_ = c.mode.hdisplay; modeH_ = c.mode.vdisplay;
        if (modeW_ < 600 || modeH_ < 600) return false;     // the MPC Sample's little screen is not for this

        DIR* d = ::opendir("/proc/self/fd");                // the app's handle: same device, allowed to set layers
        if (!d) return false;
        while (dirent* e = ::readdir(d))
        {
            char link[64], to[128];
            std::snprintf(link, sizeof link, "/proc/self/fd/%.20s", e->d_name);
            const ssize_t n = ::readlink(link, to, sizeof to - 1);
            if (n <= 0) continue;
            to[n] = 0;
            const int fd = std::atoi(e->d_name);
            if (std::strcmp(to, card) != 0 || fd == look_) continue;
            if (!master(fd)) continue;
            app_ = ::fcntl(fd, F_DUPFD_CLOEXEC, 3);         // shares the app's handle; safe if the app closes its own
            if (app_ >= 0) break;
        }
        ::closedir(d);
        return app_ >= 0;
    }
    // Is this the handle that may change the display? Re-authorising an impossible client asks without doing anything:
    // "no such client" (EINVAL) for the master, "not allowed" (EACCES / EPERM) for everyone else.
    static bool master(int fd)
    {
        drm_auth a{};
        return io(fd, DRM_IOCTL_AUTH_MAGIC, &a) == 0 || (errno != EACCES && errno != EPERM);
    }

    bool listPlanes(int fd)
    {
        uint32_t ids[64];
        drm_mode_get_plane_res r{}; r.count_planes = 64; r.plane_id_ptr = (uintptr_t)ids;
        if (io(fd, DRM_IOCTL_MODE_GETPLANERESOURCES, &r) || r.count_planes == 0 || r.count_planes > 64) return false;
        uint32_t crtcs[16];
        drm_mode_card_res cr{}; cr.count_crtcs = 16; cr.crtc_id_ptr = (uintptr_t)crtcs;
        if (io(fd, DRM_IOCTL_MODE_GETRESOURCES, &cr) || cr.count_crtcs > 16) return false;
        crtc_ = 0; appPlane_ = 0; spare_.clear();
        for (uint32_t i = 0; i < r.count_planes && !crtc_; ++i)
        {
            drm_mode_get_plane p{}; p.plane_id = ids[i];
            if (io(fd, DRM_IOCTL_MODE_GETPLANE, &p) == 0 && p.crtc_id && p.fb_id) { crtc_ = p.crtc_id; appPlane_ = ids[i]; }
        }
        if (!crtc_) return false;
        uint32_t bit = 0;
        for (uint32_t i = 0; i < cr.count_crtcs; ++i) if (crtcs[i] == crtc_) bit = 1u << i;
        uint64_t appZ = 0; bool appHasZ = property(fd, appPlane_, "zpos", appZ);
        for (uint32_t i = 0; i < r.count_planes; ++i)
        {
            uint32_t fmts[128];
            drm_mode_get_plane p{}; p.plane_id = ids[i]; p.count_format_types = 128; p.format_type_ptr = (uintptr_t)fmts;
            if (ids[i] == appPlane_ || io(fd, DRM_IOCTL_MODE_GETPLANE, &p) || p.crtc_id || p.fb_id || !(p.possible_crtcs & bit)) continue;
            if (p.count_format_types > 128 || std::find(fmts, fmts + p.count_format_types, (uint32_t)DRM_FORMAT_XRGB8888) == fmts + p.count_format_types) continue;
            uint64_t type = 0, z = 0;
            if (!property(fd, ids[i], "type", type) || type != 0) continue;            // overlay layers only, not the cursor
            if (appHasZ && property(fd, ids[i], "zpos", z) && z <= appZ) continue;     // below the app: nobody would see it
            spare_.push_back(ids[i]);
        }
        return true;
    }
    static bool property(int fd, uint32_t plane, const char* name, uint64_t& value)
    {
        uint32_t ids[64]; uint64_t vals[64];
        drm_mode_obj_get_properties o{}; o.obj_id = plane; o.obj_type = DRM_MODE_OBJECT_PLANE;
        o.count_props = 64; o.props_ptr = (uintptr_t)ids; o.prop_values_ptr = (uintptr_t)vals;
        if (io(fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &o) || o.count_props > 64) return false;
        for (uint32_t i = 0; i < o.count_props; ++i)
        {
            drm_mode_get_property p{}; p.prop_id = ids[i];
            if (io(fd, DRM_IOCTL_MODE_GETPROPERTY, &p) == 0 && std::strncmp(p.name, name, DRM_PROP_NAME_LEN) == 0) { value = vals[i]; return true; }
        }
        return false;
    }

    bool place(int w, int h)                                // a w x h picture, stretched over the panel by the chip
    {
        if (!makeBuffer(w, h)) return false;
        for (uint32_t id : spare_) if (put(id)) { plane_ = id; return true; }
        freeBuffer();
        return false;
    }
    bool put(uint32_t id)
    {
        drm_mode_set_plane s{};
        s.plane_id = id; s.crtc_id = crtc_; s.fb_id = fb_; s.crtc_w = (uint32_t)modeW_; s.crtc_h = (uint32_t)modeH_;
        s.src_w = (uint32_t)bufW_ << 16; s.src_h = (uint32_t)bufH_ << 16;
        return io(app_, DRM_IOCTL_MODE_SETPLANE, &s) == 0;
    }
    bool makeBuffer(int w, int h)
    {
        drm_mode_create_dumb c{}; c.width = (uint32_t)w; c.height = (uint32_t)h; c.bpp = 32;
        if (io(app_, DRM_IOCTL_MODE_CREATE_DUMB, &c)) return false;
        handle_ = c.handle; pitch_ = c.pitch; size_ = (size_t)c.size; bufW_ = w; bufH_ = h;
        drm_mode_map_dumb m{}; m.handle = handle_;
        drm_mode_fb_cmd2 f{}; f.width = c.width; f.height = c.height; f.pixel_format = DRM_FORMAT_XRGB8888;
        f.handles[0] = handle_; f.pitches[0] = pitch_;
        void* p = MAP_FAILED;
        if (io(app_, DRM_IOCTL_MODE_MAP_DUMB, &m) == 0)
            p = ::mmap64(nullptr, size_, PROT_READ | PROT_WRITE, MAP_SHARED, app_, (off64_t)m.offset);
        if (p == MAP_FAILED) { freeBuffer(); return false; }
        map_ = (uint8_t*)p;
        std::memset(map_, 0, size_);
        if (io(app_, DRM_IOCTL_MODE_ADDFB2, &f)) { freeBuffer(); return false; }
        fb_ = f.fb_id;
        return true;
    }
    struct Buffer { uint32_t fb, handle, pitch; int w, h; size_t size; uint8_t* map; };
    Buffer take() { const Buffer b{ fb_, handle_, pitch_, bufW_, bufH_, size_, map_ }; fb_ = handle_ = 0; map_ = nullptr; return b; }
    void give(const Buffer& b) { fb_ = b.fb; handle_ = b.handle; pitch_ = b.pitch; bufW_ = b.w; bufH_ = b.h; size_ = b.size; map_ = b.map; }
    void freeBuffer()
    {
        if (fb_) { uint32_t id = fb_; io(app_, DRM_IOCTL_MODE_RMFB, &id); fb_ = 0; }
        if (map_) { ::munmap(map_, size_); map_ = nullptr; }
        if (handle_) { drm_mode_destroy_dumb d{}; d.handle = handle_; io(app_, DRM_IOCTL_MODE_DESTROY_DUMB, &d); handle_ = 0; }
    }

    // ----- touch -----
    static bool bit(const unsigned long* b, int n) { const int w = (int)sizeof(long) * 8; return ((b[n / w] >> (n % w)) & 1) != 0; }
    void openTouch()
    {
        for (int i = 0; i < 24 && touch_ < 0; ++i)
        {
            char path[32];
            std::snprintf(path, sizeof path, "/dev/input/event%d", i);
            const int fd = ::open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) continue;
            unsigned long abs[ABS_CNT / (sizeof(long) * 8) + 1] = {}, keys[KEY_CNT / (sizeof(long) * 8) + 1] = {};
            ::ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs);
            ::ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
            if (bit(abs, ABS_MT_POSITION_X) && bit(abs, ABS_MT_POSITION_Y)) { touch_ = fd; hasKey_ = bit(keys, BTN_TOUCH); }
            else ::close(fd);
        }
        grabbed_ = false;
    }
    bool fingerDown() const
    {
        unsigned long keys[KEY_CNT / (sizeof(long) * 8) + 1] = {};
        if (hasKey_ && ::ioctl(touch_, EVIOCGKEY(sizeof keys), keys) >= 0) return bit(keys, BTN_TOUCH);
        struct { uint32_t code; int32_t v[16]; } s{};
        s.code = ABS_MT_TRACKING_ID;
        for (int32_t& v : s.v) v = -1;
        if (::ioctl(touch_, EVIOCGMTSLOTS(sizeof s), &s) < 0) return false;
        for (int32_t v : s.v) if (v >= 0) return true;
        return false;
    }

    int look_ = -1, app_ = -1, touch_ = -1;
    uint32_t crtc_ = 0, appPlane_ = 0, plane_ = 0, fb_ = 0, handle_ = 0, pitch_ = 0;
    int modeW_ = 0, modeH_ = 0, bufW_ = 0, bufH_ = 0;
    size_t size_ = 0;
    uint8_t* map_ = nullptr;
    std::vector<uint32_t> spare_, turned_, row_;
    bool tall_ = false, grabbed_ = false, hasKey_ = false, wasDown_ = false, exit_ = false;
    double checkAt_ = 0;
    TapCount taps_;
    const char* why_ = "Ready";
};

} // namespace mc

#elif defined(_WIN32) && defined(MPC_DESKTOP_EDITOR)

#ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace mc {

class FullScreen                                            // opened, fed and closed by one thread: the picture thread
{
public:
    ~FullScreen() { close(); }
    bool isOpen() const { return wnd_ != nullptr; }
    const char* why() const { return why_; }
    bool tapsWork() const { return true; }
    void resize(int, int) {}

    bool open(int, int)
    {
        close();
        HINSTANCE me = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&FullScreen::proc, &me);
        inst_ = me;
        WNDCLASSA c{}; c.lpfnWndProc = &FullScreen::proc; c.hInstance = me; c.lpszClassName = "GreasyCratezMilkcratez";
        RegisterClassA(&c);
        POINT at{}; GetCursorPos(&at);
        MONITORINFO mi{}; mi.cbSize = sizeof mi;
        GetMonitorInfoA(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &mi);
        const RECT r = mi.rcMonitor;
        wnd_ = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, c.lpszClassName, "Milkcratez", WS_POPUP, r.left, r.top, r.right - r.left, r.bottom - r.top, nullptr, nullptr, me, this);
        if (!wnd_) { why_ = "No window"; return false; }
        SetWindowLongPtrA(wnd_, GWLP_USERDATA, (LONG_PTR)this);
        taps_.reset(); exit_ = false;
        ShowWindow(wnd_, SW_SHOW); SetForegroundWindow(wnd_); SetFocus(wnd_);
        why_ = "On";
        return true;
    }
    void show(const uint32_t* px, int w, int h, bool flip)
    {
        if (!wnd_) return;
        RECT r; GetClientRect(wnd_, &r);
        BITMAPINFO b{}; b.bmiHeader.biSize = sizeof b.bmiHeader; b.bmiHeader.biWidth = w; b.bmiHeader.biHeight = -h; b.bmiHeader.biPlanes = 1; b.bmiHeader.biBitCount = 32;
        if (flip) { turned_.assign(px, px + w * h); std::reverse(turned_.begin(), turned_.end()); px = turned_.data(); }
        HDC dc = GetDC(wnd_);
        SetStretchBltMode(dc, HALFTONE);
        StretchDIBits(dc, 0, 0, r.right, r.bottom, 0, 0, w, h, px, &b, DIB_RGB_COLORS, SRCCOPY);
        ReleaseDC(wnd_, dc);
    }
    bool leaving()
    {
        MSG m;
        while (wnd_ && PeekMessageA(&m, wnd_, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        return exit_;
    }
    void close()
    {
        if (!wnd_) return;
        DestroyWindow(wnd_); wnd_ = nullptr;
        UnregisterClassA("GreasyCratezMilkcratez", inst_);
    }

private:
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
    {
        auto* me = (FullScreen*)GetWindowLongPtrA(h, GWLP_USERDATA);
        if (me && (m == WM_LBUTTONDOWN) && me->taps_.tap(nowSeconds())) me->exit_ = true;
        if (me && ((m == WM_KEYDOWN && w == VK_ESCAPE) || m == WM_CLOSE)) { me->exit_ = true; return 0; }
        if (m == WM_SETCURSOR) { SetCursor(nullptr); return TRUE; }
        if (m == WM_ERASEBKGND) return 1;
        return DefWindowProcA(h, m, w, l);
    }
    HWND wnd_ = nullptr; HINSTANCE inst_ = nullptr;
    TapCount taps_; bool exit_ = false;
    std::vector<uint32_t> turned_;
    const char* why_ = "Ready";
};

} // namespace mc

#else

namespace mc {

class FullScreen                                            // Mac, tests: no display of our own, the page shows the bars
{
public:
    bool isOpen() const { return false; }
    const char* why() const { return "Page view"; }
    bool tapsWork() const { return false; }
    bool open(int, int) { return false; }
    void resize(int, int) {}
    void show(const uint32_t*, int, int, bool) {}
    bool leaving() { return false; }
    void close() {}
};

} // namespace mc
#endif
#endif
