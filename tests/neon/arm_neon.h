// The ten NEON instructions mc_trip.h uses, in plain C++ with the exact arithmetic of the ARM manual, so that the path
// only the MPC takes can be run and checked on a PC. Tests only.
#pragma once
#include <cstdint>
struct int16x4_t { int16_t v[4]; };
struct int16x8_t { int16_t v[8]; };
inline int16_t q_(int64_t x) { return x > 32767 ? 32767 : x < -32768 ? -32768 : (int16_t)x; }
inline int16_t mul_(int16_t a, int16_t b) { return q_((2 * (int64_t)a * b + 32768) >> 16); }
inline int16x8_t vld1q_s16(const int16_t* p) { int16x8_t r; for (int i = 0; i < 8; ++i) r.v[i] = p[i]; return r; }
inline void vst1_s16(int16_t* p, int16x4_t a) { for (int i = 0; i < 4; ++i) p[i] = a.v[i]; }
inline int16x8_t vaddq_s16(int16x8_t a, int16x8_t b) { for (int i = 0; i < 8; ++i) a.v[i] = (int16_t)(a.v[i] + b.v[i]); return a; }
inline int16x8_t vsubq_s16(int16x8_t a, int16x8_t b) { for (int i = 0; i < 8; ++i) a.v[i] = (int16_t)(a.v[i] - b.v[i]); return a; }
inline int16x4_t vadd_s16(int16x4_t a, int16x4_t b) { for (int i = 0; i < 4; ++i) a.v[i] = (int16_t)(a.v[i] + b.v[i]); return a; }
inline int16x4_t vsub_s16(int16x4_t a, int16x4_t b) { for (int i = 0; i < 4; ++i) a.v[i] = (int16_t)(a.v[i] - b.v[i]); return a; }
inline int16x8_t vqrdmulhq_n_s16(int16x8_t a, int16_t n) { for (int16_t& x : a.v) x = mul_(x, n); return a; }
inline int16x4_t vqrdmulh_n_s16(int16x4_t a, int16_t n) { for (int16_t& x : a.v) x = mul_(x, n); return a; }
inline int16x4_t vget_low_s16(int16x8_t a) { return { { a.v[0], a.v[1], a.v[2], a.v[3] } }; }
inline int16x4_t vget_high_s16(int16x8_t a) { return { { a.v[4], a.v[5], a.v[6], a.v[7] } }; }
