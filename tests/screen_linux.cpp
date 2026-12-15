// Runs the MPC's full-screen code (src/mc_screen.h) against a pretend display chip and touch screen on any Linux PC.
// It proves the bookkeeping: which layer is picked, which way up the picture lands, that everything is given back, and
// that taps and the touch grab behave. It cannot prove that a real MPC's chip accepts the layer.
//   g++ -std=c++17 -g -fsanitize=address,undefined -DMC_SCREEN_TEST -Isrc tests/screen_linux.cpp -o /tmp/screen && /tmp/screen
#include <cstdarg>
#include <map>
#include <set>
#include <string>
#include "mc_screen.h"

namespace fake {
enum { kMasterFd = 500, kLookFd = 501, kTouchFd = 502, kDupFd = 503 };
struct Fb { uint32_t w, h, handle; };
std::map<uint32_t, std::vector<uint8_t>*> mem; std::map<uint32_t, Fb> fbs; std::map<uint32_t, std::pair<uint32_t, uint32_t>> dims;
uint32_t next = 100, planeFb[6] = { 0, 77, 0, 0, 0, 0 };    // plane 1 = the app's
int down = 0, grabs = 0, setplanes = 0, opens = 0, grabWhileDown = 0; bool refuseAll = false, refuseScale = false, noTouch = false, notMaster = false;
drm_mode_set_plane last{};
// plane: 1 app (zpos 1), 2 overlay below the app (zpos 0), 3 cursor (zpos 9), 4 overlay YUV only (zpos 5), 5 the right one (zpos 3)
const uint64_t zpos[6] = { 0, 1, 0, 9, 5, 3 }, type[6] = { 0, 1, 0, 2, 0, 0 };
int call(int fd, unsigned long req, void* a)
{
    auto no = [](int e) { errno = e; return -1; };
    switch (req)
    {
        case DRM_IOCTL_SET_CLIENT_CAP: return fd == kLookFd ? 0 : (std::printf("FAIL  touched the app's own handle\n"), std::exit(1), -1);
        case DRM_IOCTL_AUTH_MAGIC: return no(fd == kLookFd || notMaster ? EACCES : EINVAL);
        case DRM_IOCTL_MODE_GETPLANERESOURCES: { auto* r = (drm_mode_get_plane_res*)a; for (uint32_t i = 0; i < 5; ++i) ((uint32_t*)r->plane_id_ptr)[i] = i + 1; r->count_planes = 5; return 0; }
        case DRM_IOCTL_MODE_GETRESOURCES: { auto* r = (drm_mode_card_res*)a; ((uint32_t*)r->crtc_id_ptr)[0] = 40; ((uint32_t*)r->crtc_id_ptr)[1] = 41; r->count_crtcs = 2; return 0; }
        case DRM_IOCTL_MODE_GETCRTC: { auto* c = (drm_mode_crtc*)a; if (c->crtc_id != 41) return no(ENOENT); c->mode_valid = 1; c->mode.hdisplay = 800; c->mode.vdisplay = 1280; return 0; }
        case DRM_IOCTL_MODE_GETPLANE:
        {
            auto* p = (drm_mode_get_plane*)a; const uint32_t i = p->plane_id; p->fb_id = planeFb[i]; p->crtc_id = planeFb[i] ? 41 : 0; p->possible_crtcs = 2;
            if (p->format_type_ptr && p->count_format_types) ((uint32_t*)p->format_type_ptr)[0] = i == 4 ? DRM_FORMAT_NV12 : DRM_FORMAT_XRGB8888;
            p->count_format_types = 1; return 0;
        }
        case DRM_IOCTL_MODE_OBJ_GETPROPERTIES: { auto* o = (drm_mode_obj_get_properties*)a; auto* i = (uint32_t*)o->props_ptr; auto* v = (uint64_t*)o->prop_values_ptr; i[0] = 1; v[0] = type[o->obj_id]; i[1] = 2; v[1] = zpos[o->obj_id]; o->count_props = 2; return 0; }
        case DRM_IOCTL_MODE_GETPROPERTY: { auto* p = (drm_mode_get_property*)a; std::strcpy(p->name, p->prop_id == 1 ? "type" : "zpos"); return 0; }
        case DRM_IOCTL_MODE_CREATE_DUMB: { auto* c = (drm_mode_create_dumb*)a; c->pitch = (c->width * 4 + 255) & ~255u; c->size = (c->pitch * c->height + 4095) & ~4095ull; c->handle = next++; dims[c->handle] = { c->width, c->height }; return 0; }
        case DRM_IOCTL_MODE_MAP_DUMB: ((drm_mode_map_dumb*)a)->offset = (uint64_t)((drm_mode_map_dumb*)a)->handle << 32; return 0;
        case DRM_IOCTL_MODE_ADDFB2: { auto* f = (drm_mode_fb_cmd2*)a; f->fb_id = next++; fbs[f->fb_id] = { f->width, f->height, f->handles[0] }; return 0; }
        case DRM_IOCTL_MODE_RMFB: { const uint32_t id = *(uint32_t*)a; if (!fbs.erase(id)) return no(ENOENT); for (uint32_t& p : planeFb) if (p == id) { std::printf("FAIL  removed a picture that was still on the screen\n"); std::exit(1); } return 0; }
        case DRM_IOCTL_MODE_DESTROY_DUMB: return dims.erase(((drm_mode_destroy_dumb*)a)->handle) ? 0 : no(ENOENT);
        case DRM_IOCTL_MODE_SETPLANE:
        {
            auto* s = (drm_mode_set_plane*)a; ++setplanes;
            if (s->plane_id == 1) { std::printf("FAIL  touched the app's layer\n"); std::exit(1); }
            if (s->fb_id && (refuseAll || (refuseScale && (s->src_w >> 16) != s->crtc_w))) return no(EINVAL);
            planeFb[s->plane_id] = s->fb_id; last = *s; return 0;
        }
        case EVIOCGRAB: if (down) ++grabWhileDown; ++grabs; return 0;
    }
    if (_IOC_TYPE(req) == 'E')
    {
        std::memset(a, 0, _IOC_SIZE(req)); auto* b = (unsigned char*)a;
        auto set = [&](int n) { b[n / 8] = (unsigned char)(b[n / 8] | (1 << (n % 8))); };
        if (_IOC_NR(req) == _IOC_NR(EVIOCGKEY(0))) { if (down) set(BTN_TOUCH); return 8; }
        if (_IOC_NR(req) == 0x20 + EV_ABS) { set(ABS_MT_POSITION_X); set(ABS_MT_POSITION_Y); return 8; }
        if (_IOC_NR(req) == 0x20 + EV_KEY) { set(BTN_TOUCH); return 8; }
    }
    return no(ENOTTY);
}
} // namespace fake

extern "C" int ioctl(int fd, unsigned long req, ...) noexcept { va_list v; va_start(v, req); void* a = va_arg(v, void*); va_end(v); return fake::call(fd, req, a); }
extern "C" int open(const char* p, int, ...)
{
    const std::string s = p; int fd = -1;
    if (s == "/dev/dri/card0") fd = fake::kLookFd; else if (s == "/dev/input/event3" && !fake::noTouch) fd = fake::kTouchFd;
    if (fd < 0) { errno = ENOENT; return -1; }
    ++fake::opens; return fd;
}
extern "C" int close(int fd) { if (fd >= 500 && fd < 510) --fake::opens; return 0; }
extern "C" int fcntl64(int, int, ...) { ++fake::opens; return fake::kDupFd; }
extern "C" int fcntl(int, int, ...) { ++fake::opens; return fake::kDupFd; }
extern "C" ssize_t read(int, void*, size_t) { errno = EAGAIN; return -1; }
extern "C" ssize_t readlink(const char* p, char* to, size_t n) noexcept { (void)p; return (ssize_t)std::snprintf(to, n, "/dev/dri/card0"); }
static std::map<void*, uint32_t> maps;
extern "C" void* mmap64(void*, size_t n, int, int, int, off64_t off) noexcept { void* p = std::calloc(1, n); maps[p] = (uint32_t)(off >> 32); return p; }
extern "C" int munmap(void* p, size_t) noexcept { if (maps.erase(p)) std::free(p); return 0; }

static int bad = 0;
static void check(const char* what, bool good) { std::printf("%s  %s\n", good ? "PASS" : "FAIL", what); bad += !good; }
static uint32_t* onScreen(uint32_t& pitch, uint32_t& w, uint32_t& h)
{
    const fake::Fb f = fake::fbs.at(fake::planeFb[5]); w = f.w; h = f.h; pitch = ((w * 4 + 255) & ~255u) / 4;
    for (auto& m : maps) if (m.second == f.handle) return (uint32_t*)m.first;
    return nullptr;
}
static bool clean() { return maps.empty() && fake::fbs.empty() && fake::dims.empty() && fake::opens == 0 && fake::planeFb[5] == 0 && fake::planeFb[1] == 77; }

int main()
{
    using namespace fake;
    mc::FullScreen s;
    std::vector<uint32_t> px(480 * 300, 0); px[0] = 0xAA; px[479] = 0xBB; px[299 * 480] = 0xCC;
    down = 1;                                               // the finger is still on FULL SCREEN
    check("opens", s.open(480, 300));
    check("picks the one layer above the app that takes RGB", planeFb[5] != 0);
    check("stretched over the whole panel", last.crtc_w == 800 && last.crtc_h == 1280 && last.src_w == 300u << 16 && last.src_h == 480u << 16);
    s.show(px.data(), 480, 300, false);
    uint32_t pitch, w, h; uint32_t* m = onScreen(pitch, w, h);
    // the app's own picture on this panel: view (x, y) -> panel (y, 1279 - x)
    check("top left lands at the panel's bottom left", m[479 * pitch + 0] == 0xAA);
    check("top right lands at the panel's top left", m[0] == 0xBB);
    check("bottom left lands at the panel's bottom right", m[479 * pitch + 299] == 0xCC);
    s.show(px.data(), 480, 300, true);
    check("flipped: top left lands opposite", m[299] == 0xAA);
    for (int i = 0; i < 5; ++i) s.leaving();
    check("no grab while a finger is down", grabs == 0 && !s.tapsWork());
    down = 0; s.leaving();
    check("grab once it has lifted", grabs == 1 && s.tapsWork());
    auto tap = [&](int ms) { down = 1; bool o = s.leaving(); down = 0; o = s.leaving() || o; usleep((useconds_t)ms * 1000); return o; };
    check("two taps stay", !tap(50) && !tap(50)); usleep(800000);
    const int before = setplanes;
    for (int i = 0; i < 30; ++i) s.show(px.data(), 480, 300, false);
    check("drawing makes no display calls", setplanes == before);
    s.resize(320, 200);
    m = onScreen(pitch, w, h);
    check("smaller pictures: exchanged in place, nothing left over", setplanes == before + 1 && w == 200 && h == 320 && fbs.size() == 1 && maps.size() == 1 && s.tapsWork());
    std::vector<uint32_t> small(320 * 200, 0); small[0] = 0xDD; s.show(small.data(), 320, 200, false);
    check("and they land right", m[319 * pitch] == 0xDD);
    refuseAll = true; s.resize(640, 400); std::vector<uint32_t> big(640 * 400, 0); s.show(big.data(), 640, 400, false); refuseAll = false;
    check("a refused size keeps the old layer", w == 200 && fbs.size() == 1 && maps.size() == 1);
    check("three taps leave", !tap(50) && !tap(50) && tap(50));
    s.close();
    check("everything given back", clean());
    refuseScale = true;
    check("a chip that will not stretch gets a panel-sized picture", s.open(480, 300) && last.src_w == 800u << 16);
    s.show(px.data(), 480, 300, false); s.close(); refuseScale = false;
    check("given back", clean());
    refuseAll = true; check("no layer granted: says no and leaves nothing", !s.open(480, 300) && clean()); refuseAll = false;
    notMaster = true; check("no display handle: says no and leaves nothing", !s.open(480, 300) && clean()); notMaster = false;
    noTouch = true; check("no touch screen: opens and says taps do not work", s.open(480, 300) && !s.tapsWork()); s.close(); check("given back", clean());
    check("never grabbed under a finger", grabWhileDown == 0);
    std::printf("%s\n", bad ? "FAIL" : "PASS");
    return bad != 0;
}
