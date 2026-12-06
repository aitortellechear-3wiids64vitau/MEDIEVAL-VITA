#pragma once
#include "math3d.hpp"
#include "ui_font.hpp"
#include <cmath>
#include <cstring>
#include <algorithm>

struct ColorRGB {
  uint8_t r, g, b;
};

// Precomputed unit circle LUTs for 4, 5, 6, 8-sided prisms/cones (zero sin/cos at runtime!)
struct TrigLUT {
  float c4[5], s4[5];
  float c5[6], s5[6];
  float c6[7], s6[7];
  float c8[9], s8[9];
  TrigLUT() {
    for (int i = 0; i <= 4; ++i) { float a = i * 1.5707963f; c4[i] = std::cos(a); s4[i] = std::sin(a); }
    for (int i = 0; i <= 5; ++i) { float a = i * 1.2566371f; c5[i] = std::cos(a); s5[i] = std::sin(a); }
    for (int i = 0; i <= 6; ++i) { float a = i * 1.0471975f; c6[i] = std::cos(a); s6[i] = std::sin(a); }
    for (int i = 0; i <= 8; ++i) { float a = i * 0.7853982f; c8[i] = std::cos(a); s8[i] = std::sin(a); }
  }
};
inline const TrigLUT kTrigLUT;

struct Renderer3D {
  uint32_t* fb = nullptr;   // cached work buffer (w * h)
  uint16_t* zbuf = nullptr; // cached 16-bit invZ depth buffer (w * h), 0 = far
  int rw = SCREEN_W;
  int rh = SCREEN_H;
  int scaleDiv = 1;         // 1 = 960x544 HD, 2 = 480x272 Turbo 60fps

  Mat4 view = Mat4::identity();
  Vec3 camPos{0, 12, 12};
  Vec3 camFwd{0, -0.5f, -0.86f};
  Vec3 camRight{1, 0, 0};
  Vec3 sunDir{0.58f, 0.76f, 0.30f};
  float projScale = 640.0f;
  float fogStart = 20.0f;
  float fogEnd = 46.0f;
  ColorRGB fogCol{162, 206, 232};

  void init(uint16_t* zBufferPtr) {
    zbuf = zBufferPtr;
    sunDir = norm3({0.58f, 0.76f, 0.30f});
  }

  void beginFrame(uint32_t* targetBuf, int resDiv, const Vec3& eye, const Vec3& target, float farFog) {
    scaleDiv = (resDiv == 2) ? 2 : 1;
    rw = SCREEN_W / scaleDiv;
    rh = SCREEN_H / scaleDiv;
    projScale = 640.0f / (float)scaleDiv;
    fb = targetBuf;
    camPos = eye;
    fogEnd = farFog;
    fogStart = farFog * 0.42f;
    view = Mat4::lookAtView(eye, target, {0.0f, 1.0f, 0.0f});
    camRight = {view.m[0], view.m[1], view.m[2]};
    camFwd   = {view.m[8], view.m[9], view.m[10]};

    // Clear L2-friendly 16-bit Z-buffer fast
    std::memset(zbuf, 0, sizeof(uint16_t) * (size_t)(rw * rh));

    // Warm medieval sky gradient in cached RAM
    for (int y = 0; y < rh; ++y) {
      float t = (float)y / (float)rh;
      float g = t < 0.58f ? (t / 0.58f) : 1.0f;
      uint8_t r  = (uint8_t)(82 + (fogCol.r - 82) * g);
      uint8_t gr = (uint8_t)(144 + (fogCol.g - 144) * g);
      uint8_t b  = (uint8_t)(214 + (fogCol.b - 214) * g);
      uint32_t rowCol = rgba(r, gr, b);
      uint32_t* row = fb + y * rw;
      for (int x = 0; x < rw; ++x) row[x] = rowCol;
    }
  }

  // Blit cached 3D work buffer into 960x544 cached sysFB (direct if HD, crisp 2x2 if Turbo)
  void composeToSysFB(uint32_t* sysFB) const {
    if (scaleDiv == 1) return; // already rendered straight into sysFB!
    for (int y = 0; y < rh; ++y) {
      const uint32_t* src = fb + y * rw;
      uint32_t* d0 = sysFB + (y * 2) * SCREEN_W;
      uint32_t* d1 = d0 + SCREEN_W;
      for (int x = 0; x < rw; ++x) {
        uint32_t c = src[x];
        int dx = x * 2;
        d0[dx] = c; d0[dx + 1] = c;
        d1[dx] = c; d1[dx + 1] = c;
      }
    }
  }

  // Fast frustum visibility test before building tile/object triangles
  inline bool isPointVisible(const Vec3& p, float padRadius = 2.2f) const {
    Vec3 d = p - camPos;
    float z = dot3(d, camFwd);
    if (z < -padRadius || z > fogEnd + padRadius) return false;
    float x = dot3(d, camRight);
    float maxH = (z + padRadius) * 0.85f + padRadius * 2.0f;
    return std::fabs(x) <= maxH;
  }

  // Screen (sx, sy in 960x544 HUD coordinates) -> World ray
  void screenToRay(float sx, float sy, Vec3& outOrigin, Vec3& outDir) const {
    float pScale = 640.0f;
    float vx = (sx - SCREEN_W * 0.5f) / pScale;
    float vy = (SCREEN_H * 0.5f - sy) / pScale;
    Vec3 dir = norm3({
      view.m[0] * vx + view.m[4] * vy + view.m[8],
      view.m[1] * vx + view.m[5] * vy + view.m[9],
      view.m[2] * vx + view.m[6] * vy + view.m[10]
    });
    outOrigin = camPos;
    outDir = dir;
  }

  inline uint32_t shadeFace(ColorRGB base, const Vec3& normal, float camDist,
                            bool isDoubleSided, uint8_t tintMode) const {
    float ndotl = dot3(normal, sunDir);
    if (isDoubleSided && ndotl < 0.0f) ndotl = -ndotl;
    // Slight negative bounce fill so shadowed sides stay readable, never flat black
    float sunTerm = (ndotl > 0.0f) ? (0.64f * ndotl) : (0.08f * (-ndotl));
    float hemi = 0.5f + 0.5f * normal.y;
    float rLit = base.r * (0.34f + 0.16f * hemi + sunTerm);
    float gLit = base.g * (0.35f + 0.17f * hemi + sunTerm * 0.95f);
    float bLit = base.b * (0.39f + 0.21f * hemi + sunTerm * 0.82f);

    if (tintMode == 1) { // preview ghost tint (warm golden-green glow)
      rLit = rLit * 0.62f + 92.0f;
      gLit = gLit * 0.62f + 115.0f;
      bLit = bLit * 0.62f + 38.0f;
    } else if (tintMode == 2) { // demolish crimson highlight
      rLit = rLit * 0.45f + 145.0f;
      gLit = gLit * 0.40f + 22.0f;
      bLit = bLit * 0.40f + 22.0f;
    }

    float fogT = 0.0f;
    if (camDist > fogStart) {
      fogT = (camDist - fogStart) / std::max(1.0f, fogEnd - fogStart);
      if (fogT > 1.0f) fogT = 1.0f;
      fogT = fogT * fogT * (3.0f - 2.0f * fogT);
    }
    float invF = 1.0f - fogT;
    uint8_t rr = (uint8_t)std::clamp(rLit * invF + fogCol.r * fogT, 0.0f, 255.0f);
    uint8_t gg = (uint8_t)std::clamp(gLit * invF + fogCol.g * fogT, 0.0f, 255.0f);
    uint8_t bb = (uint8_t)std::clamp(bLit * invF + fogCol.b * fogT, 0.0f, 255.0f);
    return rgba(rr, gg, bb);
  }

  void drawTri3D(const Vec3& a, const Vec3& b, const Vec3& c, ColorRGB baseCol,
                 bool doubleSided = false, uint8_t tintMode = 0) const {
    Vec3 e1 = b - a;
    Vec3 e2 = c - a;
    Vec3 n = cross3(e1, e2);
    float nLenSq = dot3(n, n);
    if (nLenSq < 1e-8f) return;

    Vec3 viewVec = a - camPos;
    float facing = dot3(n, viewVec);
    if (!doubleSided && facing >= 0.0f) return;

    Vec3 nNorm = n * (1.0f / std::sqrt(nLenSq));
    if (doubleSided && facing > 0.0f) nNorm = nNorm * -1.0f;

    Vec3 va = view.mulPoint(a);
    Vec3 vb = view.mulPoint(b);
    Vec3 vc = view.mulPoint(c);

    constexpr float kNear = 0.35f;
    if (va.z < kNear && vb.z < kNear && vc.z < kNear) return;
    float avgDist = (va.z + vb.z + vc.z) * 0.333333f;
    if (avgDist > fogEnd + 4.0f) return;

    uint32_t packed = shadeFace(baseCol, nNorm, avgDist, doubleSided, tintMode);

    if (va.z >= kNear && vb.z >= kNear && vc.z >= kNear) {
      rasterizeCamTri(va, vb, vc, packed);
      return;
    }

    // Near-plane clip
    Vec3 poly[4];
    int nOut = 0;
    const Vec3 inV[3] = {va, vb, vc};
    for (int i = 0; i < 3; ++i) {
      const Vec3& p0 = inV[i];
      const Vec3& p1 = inV[(i + 1) % 3];
      bool in0 = p0.z >= kNear;
      bool in1 = p1.z >= kNear;
      if (in0 && in1) {
        poly[nOut++] = p1;
      } else if (in0 && !in1) {
        float t = (kNear - p0.z) / (p1.z - p0.z);
        poly[nOut++] = p0 + (p1 - p0) * t;
      } else if (!in0 && in1) {
        float t = (kNear - p0.z) / (p1.z - p0.z);
        poly[nOut++] = p0 + (p1 - p0) * t;
        poly[nOut++] = p1;
      }
    }
    if (nOut < 3) return;
    rasterizeCamTri(poly[0], poly[1], poly[2], packed);
    if (nOut == 4) rasterizeCamTri(poly[0], poly[2], poly[3], packed);
  }

  void drawQuad3D(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                  ColorRGB col, bool doubleSided = false, uint8_t tintMode = 0) const {
    drawTri3D(a, b, c, col, doubleSided, tintMode);
    drawTri3D(a, c, d, col, doubleSided, tintMode);
  }

  // Right-handed local->world rotation around +Y:
  // local +Z -> world (+sin(yaw), 0, +cos(yaw)), matching atan2(moveX, moveZ)!
  static inline Vec3 rotLocal(const Vec3& center, float lx, float ly, float lz, float cs, float sn) {
    return {
      center.x + lx * cs + lz * sn,
      center.y + ly,
      center.z - lx * sn + lz * cs
    };
  }

  // Box with optional X-pitch tilt (for horse necks, tails, swords, pitched planks) and Y-yaw
  void drawOrientedBox(const Vec3& center, float sx, float sy, float sz,
                       float pitchX, float yawY, ColorRGB col, uint8_t tintMode = 0) const {
    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    float cp = std::cos(pitchX), sp = std::sin(pitchX);
    float cy = std::cos(yawY),   syw = std::sin(yawY);

    auto xf = [&](float lx, float ly, float lz) -> Vec3 {
      float py = ly * cp - lz * sp;
      float pz = ly * sp + lz * cp;
      return {
        center.x + lx * cy + pz * syw,
        center.y + py,
        center.z - lx * syw + pz * cy
      };
    };

    Vec3 v000 = xf(-hx, -hy, -hz), v100 = xf( hx, -hy, -hz);
    Vec3 v101 = xf( hx, -hy,  hz), v001 = xf(-hx, -hy,  hz);
    Vec3 v010 = xf(-hx,  hy, -hz), v110 = xf( hx,  hy, -hz);
    Vec3 v111 = xf( hx,  hy,  hz), v011 = xf(-hx,  hy,  hz);

    drawQuad3D(v010, v011, v111, v110, col, false, tintMode); // Top
    drawQuad3D(v001, v101, v111, v011, col, false, tintMode); // +Z Front
    drawQuad3D(v100, v000, v010, v110, col, false, tintMode); // -Z Back
    drawQuad3D(v101, v100, v110, v111, col, false, tintMode); // +X Right
    drawQuad3D(v000, v001, v011, v010, col, false, tintMode); // -X Left
  }

  inline void drawBox(const Vec3& center, float sx, float sy, float sz,
                      float yawY, ColorRGB col, uint8_t tintMode = 0) const {
    drawOrientedBox(center, sx, sy, sz, 0.0f, yawY, col, tintMode);
  }

  // Fast LUT-based Pyramid / Cone (sides: 4, 5, 6, or 8)
  void drawPyramid(const Vec3& baseCenter, float r, float h, int sides, float rotY,
                   ColorRGB col, uint8_t tintMode = 0) const {
    const float* cl = (sides == 4) ? kTrigLUT.c4 : (sides == 5) ? kTrigLUT.c5 : (sides == 6) ? kTrigLUT.c6 : kTrigLUT.c8;
    const float* sl = (sides == 4) ? kTrigLUT.s4 : (sides == 5) ? kTrigLUT.s5 : (sides == 6) ? kTrigLUT.s6 : kTrigLUT.s8;
    int n = (sides == 4 || sides == 5 || sides == 6) ? sides : 8;
    float cy = std::cos(rotY), sy = std::sin(rotY);
    Vec3 apex{baseCenter.x, baseCenter.y + h, baseCenter.z};
    for (int i = 0; i < n; ++i) {
      float lx0 = cl[i] * r,     lz0 = sl[i] * r;
      float lx1 = cl[i + 1] * r, lz1 = sl[i + 1] * r;
      Vec3 p0 = rotLocal(baseCenter, lx0, 0.0f, lz0, cy, sy);
      Vec3 p1 = rotLocal(baseCenter, lx1, 0.0f, lz1, cy, sy);
      drawTri3D(p0, p1, apex, col, false, tintMode);
    }
  }

  // Fast LUT-based Cylinder (sides: 4, 5, 6, or 8)
  void drawCylinder(const Vec3& baseCenter, float r, float h, int sides, float rotY,
                    ColorRGB col, uint8_t tintMode = 0) const {
    const float* cl = (sides == 4) ? kTrigLUT.c4 : (sides == 5) ? kTrigLUT.c5 : (sides == 6) ? kTrigLUT.c6 : kTrigLUT.c8;
    const float* sl = (sides == 4) ? kTrigLUT.s4 : (sides == 5) ? kTrigLUT.s5 : (sides == 6) ? kTrigLUT.s6 : kTrigLUT.s8;
    int n = (sides == 4 || sides == 5 || sides == 6) ? sides : 8;
    float cy = std::cos(rotY), sy = std::sin(rotY);
    Vec3 tc{baseCenter.x, baseCenter.y + h, baseCenter.z};
    for (int i = 0; i < n; ++i) {
      float lx0 = cl[i] * r,     lz0 = sl[i] * r;
      float lx1 = cl[i + 1] * r, lz1 = sl[i + 1] * r;
      Vec3 b0 = rotLocal(baseCenter, lx0, 0.0f, lz0, cy, sy);
      Vec3 b1 = rotLocal(baseCenter, lx1, 0.0f, lz1, cy, sy);
      Vec3 t0{b0.x, b0.y + h, b0.z};
      Vec3 t1{b1.x, b1.y + h, b1.z};
      drawQuad3D(b0, b1, t1, t0, col, false, tintMode);
      drawTri3D(t0, t1, tc, col, false, tintMode);
    }
  }

  void drawGableRoof(const Vec3& baseCenter, float sx, float h, float sz,
                     float rotY, ColorRGB roofCol, ColorRGB wallCol, uint8_t tintMode = 0) const {
    float hx = sx * 0.5f, hz = sz * 0.5f;
    float cy = std::cos(rotY), sy = std::sin(rotY);
    Vec3 b00 = rotLocal(baseCenter, -hx, 0, -hz, cy, sy);
    Vec3 b10 = rotLocal(baseCenter,  hx, 0, -hz, cy, sy);
    Vec3 b11 = rotLocal(baseCenter,  hx, 0,  hz, cy, sy);
    Vec3 b01 = rotLocal(baseCenter, -hx, 0,  hz, cy, sy);
    Vec3 r0  = rotLocal(baseCenter, 0, h, -hz, cy, sy);
    Vec3 r1  = rotLocal(baseCenter, 0, h,  hz, cy, sy);
    drawQuad3D(b00, b01, r1, r0, roofCol, false, tintMode);
    drawQuad3D(b11, b10, r0, r1, roofCol, false, tintMode);
    drawTri3D(b10, b00, r0, wallCol, false, tintMode);
    drawTri3D(b01, b11, r1, wallCol, false, tintMode);
  }

  // Bright 3D ground cursor bracket + facing arrow on terrain corners
  void drawGroundCursor(float gx, float gz, float h00, float h10, float h01, float h11,
                        float rotY, bool demolish) const {
    ColorRGB col = demolish ? ColorRGB{245, 58, 52} : ColorRGB{252, 212, 68};
    float y00 = h00 + 0.06f, y10 = h10 + 0.06f, y01 = h01 + 0.06f, y11 = h11 + 0.06f;
    float avgY = (y00 + y10 + y01 + y11) * 0.25f;
    float x0 = gx - 0.50f, x1 = gx + 0.50f;
    float z0 = gz - 0.50f, z1 = gz + 0.50f;
    float t = 0.09f;
    // 4 crisp edge strips along tile borders
    drawQuad3D({x0, y00, z0}, {x0, y00, z0 + t}, {x1, y10, z0 + t}, {x1, y10, z0}, col, true);
    drawQuad3D({x0, y01, z1 - t}, {x0, y01, z1}, {x1, y11, z1}, {x1, y11, z1 - t}, col, true);
    drawQuad3D({x0, y00, z0}, {x0, y01, z1}, {x0 + t, y01, z1}, {x0 + t, y00, z0}, col, true);
    drawQuad3D({x1 - t, y10, z0}, {x1 - t, y11, z1}, {x1, y11, z1}, {x1, y10, z0}, col, true);

    // Facing arrow when placing directional buildings
    if (!demolish) {
      float cy = std::cos(rotY), sy = std::sin(rotY);
      Vec3 c{gx, avgY + 0.04f, gz};
      Vec3 tip = rotLocal(c, 0.0f, 0.0f, 0.42f, cy, sy);
      Vec3 wL  = rotLocal(c, -0.18f, 0.0f, 0.14f, cy, sy);
      Vec3 wR  = rotLocal(c,  0.18f, 0.0f, 0.14f, cy, sy);
      drawTri3D(wL, tip, wR, {255, 248, 210}, true);
    }
  }

private:
  struct ScrV { float x, y, depth; }; // depth in [1..65534] proportional to 1/camZ

  inline ScrV projectCam(const Vec3& v) const {
    float iz = 1.0f / v.z;
    // Map 0.35 / camZ to 1..65534 (higher = closer!)
    float d = (0.35f * 65534.0f) * iz;
    if (d < 1.0f) d = 1.0f;
    if (d > 65534.0f) d = 65534.0f;
    return {
      (float)rw * 0.5f + v.x * projScale * iz,
      (float)rh * 0.5f - v.y * projScale * iz,
      d
    };
  }

  // Ultra-fast integer scanline triangle rasterizer (16.16 fixed point X & depth)
  void rasterizeCamTri(const Vec3& c0, const Vec3& c1, const Vec3& c2, uint32_t col) const {
    ScrV p0 = projectCam(c0);
    ScrV p1 = projectCam(c1);
    ScrV p2 = projectCam(c2);

    float area = (p1.x - p0.x) * (p2.y - p0.y) - (p2.x - p0.x) * (p1.y - p0.y);
    if (std::fabs(area) < 0.25f) return;

    // Sort vertices top-to-bottom: p0.y <= p1.y <= p2.y
    if (p0.y > p1.y) std::swap(p0, p1);
    if (p1.y > p2.y) std::swap(p1, p2);
    if (p0.y > p1.y) std::swap(p0, p1);

    int yStart = std::max(0, (int)std::ceil(p0.y - 0.5f));
    int yEnd   = std::min(rh - 1, (int)std::floor(p2.y - 0.5f));
    if (yStart > yEnd) return;

    float totalH = p2.y - p0.y;
    if (totalH < 0.001f) return;

    // Horizontal depth gradient dz/dx across the triangle plane (exact linear in 1/z!)
    float denom = (p1.x - p0.x) * (p2.y - p0.y) - (p2.x - p0.x) * (p1.y - p0.y);
    if (std::fabs(denom) < 1e-4f) return;
    float dzdx = ((p1.depth - p0.depth) * (p2.y - p0.y) - (p2.depth - p0.depth) * (p1.y - p0.y)) / denom;
    int32_t dzdxFP = (int32_t)(dzdx * 65536.0f);

    float invTotal = 1.0f / totalH;
    float dxdLong  = (p2.x - p0.x) * invTotal;
    float dzdLong  = (p2.depth - p0.depth) * invTotal;

    int yMid = (int)std::floor(p1.y - 0.5f);

    auto drawSpan = [&](int y, float fxA, float fzA, float fxB) {
      if (fxA > fxB) {
        // Need depth at left edge: fzB = fzA + (fxB - fxA)*dzdx
        fzA += (fxB - fxA) * dzdx;
        std::swap(fxA, fxB);
      }
      int xL = (int)std::ceil(fxA - 0.5f);
      int xR = (int)std::floor(fxB - 0.5f);
      if (xL < 0) {
        fzA += (float)(-xL) * dzdx;
        xL = 0;
      } else {
        fzA += ((float)xL + 0.5f - fxA) * dzdx;
      }
      if (xR >= rw) xR = rw - 1;
      if (xL > xR) return;

      int32_t zFP = (int32_t)(fzA * 65536.0f);
      uint32_t* frow = fb + y * rw;
      uint16_t* zrow = zbuf + y * rw;
      for (int x = xL; x <= xR; ++x) {
        int32_t zVal = zFP >> 16;
        uint16_t z16 = (uint16_t)(zVal < 1 ? 1 : (zVal > 65534 ? 65534 : zVal));
        if (z16 > zrow[x]) {
          zrow[x] = z16;
          frow[x] = col;
        }
        zFP += dzdxFP;
      }
    };

    // Upper half: p0 -> p1
    if (p1.y - p0.y > 0.001f) {
      float invU = 1.0f / (p1.y - p0.y);
      float dxdShort = (p1.x - p0.x) * invU;
      int yStop = std::min(yEnd, yMid);
      for (int y = yStart; y <= yStop; ++y) {
        float sy = (float)y + 0.5f;
        float tL = sy - p0.y;
        drawSpan(y, p0.x + tL * dxdLong, p0.depth + tL * dzdLong, p0.x + tL * dxdShort);
      }
    }

    // Lower half: p1 -> p2
    if (p2.y - p1.y > 0.001f) {
      float invL = 1.0f / (p2.y - p1.y);
      float dxdShort = (p2.x - p1.x) * invL;
      int yBegin = std::max(yStart, yMid + 1);
      for (int y = yBegin; y <= yEnd; ++y) {
        float sy = (float)y + 0.5f;
        float tL = sy - p0.y;
        float tS = sy - p1.y;
        drawSpan(y, p0.x + tL * dxdLong, p0.depth + tL * dzdLong, p1.x + tS * dxdShort);
      }
    }
  }
};
