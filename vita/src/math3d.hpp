#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>

struct Vec3 {
  float x, y, z;
  constexpr Vec3() : x(0), y(0), z(0) {}
  constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
  Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
  Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
  Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
};

inline float dot3(const Vec3& a, const Vec3& b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 cross3(const Vec3& a, const Vec3& b) {
  return {
    a.y * b.z - a.z * b.y,
    a.z * b.x - a.x * b.z,
    a.x * b.y - a.y * b.x
  };
}

inline Vec3 norm3(const Vec3& v) {
  float l = std::sqrt(dot3(v, v));
  if (l < 1e-6f) return {0.0f, 1.0f, 0.0f};
  float inv = 1.0f / l;
  return {v.x * inv, v.y * inv, v.z * inv};
}

struct Mat4 {
  float m[16]; // row-major 4x4

  static Mat4 identity() {
    Mat4 r{};
    r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
    return r;
  }

  static Mat4 lookAtView(const Vec3& eye, const Vec3& target, const Vec3& up) {
    // Forward into camera +Z in view space for simple left-handed camera space (X right, Y up, +Z forward)
    Vec3 f = norm3(target - eye);
    Vec3 r = norm3(cross3(up, f));
    Vec3 u = cross3(f, r);
    Mat4 v{};
    v.m[0] = r.x; v.m[1] = r.y; v.m[2]  = r.z; v.m[3]  = -dot3(r, eye);
    v.m[4] = u.x; v.m[5] = u.y; v.m[6]  = u.z; v.m[7]  = -dot3(u, eye);
    v.m[8] = f.x; v.m[9] = f.y; v.m[10] = f.z; v.m[11] = -dot3(f, eye);
    v.m[15] = 1.0f;
    return v;
  }

  Vec3 mulPoint(const Vec3& p) const {
    return {
      m[0] * p.x + m[1] * p.y + m[2]  * p.z + m[3],
      m[4] * p.x + m[5] * p.y + m[6]  * p.z + m[7],
      m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]
    };
  }
};

// Deterministic 2D hash & smooth value noise for world generation
inline uint32_t hashU32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

inline float hash2D(int ix, int iz, uint32_t seed) {
  uint32_t h = hashU32((uint32_t)ix * 374761393U + (uint32_t)iz * 668265263U + seed * 1442695041U);
  return (h & 0xFFFFFFU) / 16777216.0f;
}

inline float smoothstep01(float t) {
  return t * t * (3.0f - 2.0f * t);
}

inline float valNoise2D(float x, float z, uint32_t seed) {
  int ix = (int)std::floor(x);
  int iz = (int)std::floor(z);
  float fx = smoothstep01(x - ix);
  float fz = smoothstep01(z - iz);
  float v00 = hash2D(ix, iz, seed);
  float v10 = hash2D(ix + 1, iz, seed);
  float v01 = hash2D(ix, iz + 1, seed);
  float v11 = hash2D(ix + 1, iz + 1, seed);
  float vx0 = v00 + (v10 - v00) * fx;
  float vx1 = v01 + (v11 - v01) * fx;
  return vx0 + (vx1 - vx0) * fz;
}

inline float fbm2(float x, float z, uint32_t seed, int octaves = 4) {
  float sum = 0.0f;
  float amp = 0.5f;
  float freq = 1.0f;
  float norm = 0.0f;
  for (int i = 0; i < octaves; ++i) {
    sum += valNoise2D(x * freq, z * freq, seed + (uint32_t)i * 97U) * amp;
    norm += amp;
    amp *= 0.5f;
    freq *= 2.02f;
  }
  return sum / norm;
}

inline float ridged2(float x, float z, uint32_t seed, int octaves = 4) {
  float sum = 0.0f;
  float amp = 0.5f;
  float freq = 1.0f;
  float norm = 0.0f;
  for (int i = 0; i < octaves; ++i) {
    float n = valNoise2D(x * freq, z * freq, seed + (uint32_t)i * 131U);
    float r = 1.0f - std::fabs(n * 2.0f - 1.0f);
    sum += r * r * amp;
    norm += amp;
    amp *= 0.5f;
    freq *= 2.05f;
  }
  return sum / norm;
}
