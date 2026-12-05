#pragma once
#include "math3d.hpp"
#include "ui_font.hpp"
#include <cmath>
#include <cstring>
#include <algorithm>

struct ColorRGB {
  uint8_t r, g, b;
};

struct Renderer3D {
  uint32_t* fb = nullptr;
  float* zbuf = nullptr; // size SCREEN_W * SCREEN_H, stores invZ (1.0f / camZ)

  Mat4 view = Mat4::identity();
  Vec3 camPos{0, 12, 12};
  Vec3 sunDir{0.55f, 0.78f, 0.30f};
  float projScaleX = 680.0f;
  float projScaleY = 680.0f;
  float fogStart = 28.0f;
  float fogEnd = 62.0f;
  ColorRGB fogCol{162, 206, 230};

  void init(float* zBufferPtr) {
    zbuf = zBufferPtr;
    sunDir = norm3({0.58f, 0.76f, 0.30f});
    // Vertical FOV ~ 46 deg -> fy = (544/2) / tan(23 deg) ~ 640
    projScaleY = 640.0f;
    projScaleX = 640.0f;
  }

  void beginFrame(uint32_t* framebuffer, const Vec3& eye, const Vec3& target, float farFog = 60.0f) {
    fb = framebuffer;
    camPos = eye;
    fogEnd = farFog;
    fogStart = farFog * 0.45f;
    view = Mat4::lookAtView(eye, target, {0.0f, 1.0f, 0.0f});

    // Clear Z-buffer
    std::memset(zbuf, 0, sizeof(float) * SCREEN_W * SCREEN_H);

    // Draw gradient sky across framebuffer fast
    for (int y = 0; y < SCREEN_H; ++y) {
      float t = (float)y / (float)SCREEN_H;
      float g = t < 0.55f ? (t / 0.55f) : 1.0f;
      uint8_t r = (uint8_t)(88 + (fogCol.r - 88) * g);
      uint8_t gr = (uint8_t)(148 + (fogCol.g - 148) * g);
      uint8_t b = (uint8_t)(214 + (fogCol.b - 214) * g);
      uint32_t rowCol = rgba(r, gr, b);
      uint32_t* row = fb + y * SCREEN_W;
      for (int x = 0; x < SCREEN_W; ++x) row[x] = rowCol;
    }
  }

  // Screen (sx, sy) -> World ray direction for touchscreen raycasting
  void screenToRay(float sx, float sy, Vec3& outOrigin, Vec3& outDir) const {
    float vx = (sx - SCREEN_W * 0.5f) / projScaleX;
    float vy = (SCREEN_H * 0.5f - sy) / projScaleY;
    // View matrix rows: row0 = right, row1 = up, row2 = forward
    Vec3 dir = norm3({
      view.m[0] * vx + view.m[4] * vy + view.m[8],
      view.m[1] * vx + view.m[5] * vy + view.m[9],
      view.m[2] * vx + view.m[6] * vy + view.m[10]
    });
    outOrigin = camPos;
    outDir = dir;
  }

  static inline ColorRGB shadeColor(ColorRGB base, const Vec3& normal, float camDist,
                                    float fogStartD, float fogEndD, ColorRGB fogC,
                                    const Vec3& sDir, bool isDoubleSided = false, uint8_t tintMode = 0) {
    float ndotl = dot3(normal, sDir);
    if (isDoubleSided && ndotl < 0.0f) ndotl = -ndotl;
    ndotl = std::max(0.0f, ndotl);
    // Warm sunlight + cool sky hemisphere ambient
    float hemi = 0.5f + 0.5f * normal.y;
    float rLit = base.r * (0.34f + 0.16f * hemi + 0.62f * ndotl);
    float gLit = base.g * (0.35f + 0.17f * hemi + 0.58f * ndotl);
    float bLit = base.b * (0.38f + 0.22f * hemi + 0.48f * ndotl);

    // Optional highlight / demolish tint
    if (tintMode == 1) { // preview valid tint (golden-emerald glow)
      rLit = rLit * 0.65f + 85.0f;
      gLit = gLit * 0.65f + 110.0f;
      bLit = bLit * 0.65f + 35.0f;
    } else if (tintMode == 2) { // demolish red highlight
      rLit = rLit * 0.50f + 135.0f;
      gLit = gLit * 0.45f + 22.0f;
      bLit = bLit * 0.45f + 22.0f;
    }

    float fogT = 0.0f;
    if (camDist > fogStartD) {
      fogT = (camDist - fogStartD) / std::max(1.0f, fogEndD - fogStartD);
      if (fogT > 1.0f) fogT = 1.0f;
      fogT = fogT * fogT * (3.0f - 2.0f * fogT);
    }
    float invF = 1.0f - fogT;
    uint8_t rr = (uint8_t)std::clamp(rLit * invF + fogC.r * fogT, 0.0f, 255.0f);
    uint8_t gg = (uint8_t)std::clamp(gLit * invF + fogC.g * fogT, 0.0f, 255.0f);
    uint8_t bb = (uint8_t)std::clamp(bLit * invF + fogC.b * fogT, 0.0f, 255.0f);
    return {rr, gg, bb};
  }

  void drawTri3D(const Vec3& a, const Vec3& b, const Vec3& c, ColorRGB baseCol,
                 bool doubleSided = false, uint8_t tintMode = 0) const {
    // Compute world normal and backface check in world/view space
    Vec3 e1 = b - a;
    Vec3 e2 = c - a;
    Vec3 n = cross3(e1, e2);
    float nLenSq = dot3(n, n);
    if (nLenSq < 1e-9f) return;
    Vec3 viewVec = a - camPos;
    float facing = dot3(n, viewVec);
    if (!doubleSided && facing >= 0.0f) return;

    Vec3 nNorm = n * (1.0f / std::sqrt(nLenSq));
    if (doubleSided && facing > 0.0f) nNorm = nNorm * -1.0f;

    // Transform vertices to camera space
    Vec3 va = view.mulPoint(a);
    Vec3 vb = view.mulPoint(b);
    Vec3 vc = view.mulPoint(c);

    constexpr float kNear = 0.35f;
    // Quick far/near reject
    if (va.z < kNear && vb.z < kNear && vc.z < kNear) return;

    float avgDist = (va.z + vb.z + vc.z) * 0.333333f;
    if (avgDist > fogEnd + 6.0f) return;

    ColorRGB shaded = shadeColor(baseCol, nNorm, avgDist, fogStart, fogEnd, fogCol, sunDir, doubleSided, tintMode);
    uint32_t packed = rgba(shaded.r, shaded.g, shaded.b);

    // Near-plane clip (produces 0, 1, or 2 triangles)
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

  // Axis/yaw-rotated box helper for ultra-clean medieval buildings
  void drawBox(const Vec3& center, float sx, float sy, float sz,
               float rotY, ColorRGB col, uint8_t tintMode = 0) const {
    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    float cs = std::cos(rotY), sn = std::sin(rotY);
    auto xf = [&](float lx, float ly, float lz) -> Vec3 {
      return {
        center.x + lx * cs - lz * sn,
        center.y + ly,
        center.z + lx * sn + lz * cs
      };
    };
    Vec3 v000 = xf(-hx, -hy, -hz), v100 = xf( hx, -hy, -hz);
    Vec3 v101 = xf( hx, -hy,  hz), v001 = xf(-hx, -hy,  hz);
    Vec3 v010 = xf(-hx,  hy, -hz), v110 = xf( hx,  hy, -hz);
    Vec3 v111 = xf( hx,  hy,  hz), v011 = xf(-hx,  hy,  hz);

    // Outward CCW winding when viewed from outside (+Y up)
    drawQuad3D(v010, v011, v111, v110, col, false, tintMode); // Top
    drawQuad3D(v001, v101, v111, v011, col, false, tintMode); // +Z Front
    drawQuad3D(v100, v000, v010, v110, col, false, tintMode); // -Z Back
    drawQuad3D(v101, v100, v110, v111, col, false, tintMode); // +X Right
    drawQuad3D(v000, v001, v011, v010, col, false, tintMode); // -X Left
  }

  // Pyramid / Roof / Cone (N sides)
  void drawPyramid(const Vec3& baseCenter, float r, float h, int sides, float rotY,
                   ColorRGB col, uint8_t tintMode = 0) const {
    Vec3 apex{baseCenter.x, baseCenter.y + h, baseCenter.z};
    float step = 6.2831853f / (float)sides;
    for (int i = 0; i < sides; ++i) {
      float a0 = rotY + step * (float)i;
      float a1 = rotY + step * (float)(i + 1);
      Vec3 p0{baseCenter.x + std::cos(a0) * r, baseCenter.y, baseCenter.z + std::sin(a0) * r};
      Vec3 p1{baseCenter.x + std::cos(a1) * r, baseCenter.y, baseCenter.z + std::sin(a1) * r};
      drawTri3D(p1, p0, apex, col, false, tintMode);
    }
  }

  // Gabled pitched roof (classic medieval house roof)
  void drawGableRoof(const Vec3& baseCenter, float sx, float h, float sz,
                     float rotY, ColorRGB roofCol, ColorRGB wallCol, uint8_t tintMode = 0) const {
    float hx = sx * 0.5f, hz = sz * 0.5f;
    float cs = std::cos(rotY), sn = std::sin(rotY);
    auto xf = [&](float lx, float ly, float lz) -> Vec3 {
      return {
        baseCenter.x + lx * cs - lz * sn,
        baseCenter.y + ly,
        baseCenter.z + lx * sn + lz * cs
      };
    };
    Vec3 b00 = xf(-hx, 0, -hz), b10 = xf(hx, 0, -hz);
    Vec3 b11 = xf( hx, 0,  hz), b01 = xf(-hx, 0,  hz);
    Vec3 r0  = xf(0, h, -hz),   r1  = xf(0, h,  hz);
    // Two slopes
    drawQuad3D(b00, b01, r1, r0, roofCol, false, tintMode);
    drawQuad3D(b11, b10, r0, r1, roofCol, false, tintMode);
    // Two gable triangles
    drawTri3D(b10, b00, r0, wallCol, false, tintMode);
    drawTri3D(b01, b11, r1, wallCol, false, tintMode);
  }

  // 4-sided prism cylinder (fast for towers, trunks, pillars)
  void drawCylinder(const Vec3& baseCenter, float r, float h, int sides, float rotY,
                    ColorRGB col, uint8_t tintMode = 0) const {
    float step = 6.2831853f / (float)sides;
    for (int i = 0; i < sides; ++i) {
      float a0 = rotY + step * (float)i;
      float a1 = rotY + step * (float)(i + 1);
      float c0 = std::cos(a0) * r, s0 = std::sin(a0) * r;
      float c1 = std::cos(a1) * r, s1 = std::sin(a1) * r;
      Vec3 b0{baseCenter.x + c0, baseCenter.y,     baseCenter.z + s0};
      Vec3 b1{baseCenter.x + c1, baseCenter.y,     baseCenter.z + s1};
      Vec3 t1{baseCenter.x + c1, baseCenter.y + h, baseCenter.z + s1};
      Vec3 t0{baseCenter.x + c0, baseCenter.y + h, baseCenter.z + s0};
      drawQuad3D(b1, b0, t0, t1, col, false, tintMode);
    }
    // Top cap
    Vec3 tc{baseCenter.x, baseCenter.y + h, baseCenter.z};
    for (int i = 0; i < sides; ++i) {
      float a0 = rotY + step * (float)i;
      float a1 = rotY + step * (float)(i + 1);
      Vec3 t0{baseCenter.x + std::cos(a0) * r, baseCenter.y + h, baseCenter.z + std::sin(a0) * r};
      Vec3 t1{baseCenter.x + std::cos(a1) * r, baseCenter.y + h, baseCenter.z + std::sin(a1) * r};
      drawTri3D(t1, t0, tc, col, false, tintMode);
    }
  }

private:
  struct ScrV { float x, y, invZ; };

  inline ScrV projectCam(const Vec3& v) const {
    float iz = 1.0f / v.z;
    return {
      SCREEN_W * 0.5f + v.x * projScaleX * iz,
      SCREEN_H * 0.5f - v.y * projScaleY * iz,
      iz
    };
  }

  void rasterizeCamTri(const Vec3& c0, const Vec3& c1, const Vec3& c2, uint32_t col) const {
    ScrV p0 = projectCam(c0);
    ScrV p1 = projectCam(c1);
    ScrV p2 = projectCam(c2);

    float area = (p1.x - p0.x) * (p2.y - p0.y) - (p2.x - p0.x) * (p1.y - p0.y);
    if (std::fabs(area) < 0.25f) return;

    if (area < 0.0f) {
      std::swap(p1, p2);
      area = -area;
    }

    int minX = std::max(0, (int)std::floor(std::min({p0.x, p1.x, p2.x})));
    int maxX = std::min(SCREEN_W - 1, (int)std::ceil(std::max({p0.x, p1.x, p2.x})));
    int minY = std::max(0, (int)std::floor(std::min({p0.y, p1.y, p2.y})));
    int maxY = std::min(SCREEN_H - 1, (int)std::ceil(std::max({p0.y, p1.y, p2.y})));
    if (minX > maxX || minY > maxY) return;

    float invArea = 1.0f / area;

    // Edge equations E(x, y) = A*x + B*y + C (positive inside CCW)
    float A0 = p1.y - p2.y, B0 = p2.x - p1.x;
    float A1 = p2.y - p0.y, B1 = p0.x - p2.x;
    float A2 = p0.y - p1.y, B2 = p1.x - p0.x;

    float sx0 = (float)minX + 0.5f;
    float sy0 = (float)minY + 0.5f;

    float e0Row = (p2.x - p1.x) * (sy0 - p1.y) - (p2.y - p1.y) * (sx0 - p1.x);
    float e1Row = (p0.x - p2.x) * (sy0 - p2.y) - (p0.y - p2.y) * (sx0 - p2.x);
    float e2Row = (p1.x - p0.x) * (sy0 - p0.y) - (p1.y - p0.y) * (sx0 - p0.x);

    // Note: (p2.x - p1.x)*(y - p1.y) - (p2.y - p1.y)*(x - p1.x) has d/dx = -(p2.y-p1.y) = A0, d/dy = (p2.x-p1.x) = B0
    // Verify consistency: E0 = A0*(x - p1.x) + B0*(y - p1.y)
    e0Row = A0 * (sx0 - p1.x) + B0 * (sy0 - p1.y);
    e1Row = A1 * (sx0 - p2.x) + B1 * (sy0 - p2.y);
    e2Row = A2 * (sx0 - p0.x) + B2 * (sy0 - p0.y);

    // Linear invZ derivatives
    float dzdx = (p0.invZ * A0 + p1.invZ * A1 + p2.invZ * A2) * invArea;

    for (int y = minY; y <= maxY; ++y) {
      float w0 = e0Row;
      float w1 = e1Row;
      float w2 = e2Row;
      float iz = (w0 * p0.invZ + w1 * p1.invZ + w2 * p2.invZ) * invArea;
      int rowIdx = y * SCREEN_W;
      uint32_t* frow = fb + rowIdx;
      float* zrow = zbuf + rowIdx;

      for (int x = minX; x <= maxX; ++x) {
        if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
          if (iz > zrow[x]) {
            zrow[x] = iz;
            frow[x] = col;
          }
        }
        w0 += A0;
        w1 += A1;
        w2 += A2;
        iz += dzdx;
      }
      e0Row += B0;
      e1Row += B1;
      e2Row += B2;
    }
  }
};
