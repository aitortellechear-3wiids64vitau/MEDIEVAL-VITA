#pragma once
#include "renderer3d.hpp"
#include "world.hpp"
#include <cmath>

inline ColorRGB getPlayerBannerColor(uint8_t idx) {
  static const ColorRGB kPal[6] = {
    {206, 48, 38},   // Rojo Real
    {42, 112, 204},  // Azul Zafiro
    {222, 172, 46},  // Oro Imperial
    {48, 152, 76},   // Verde Esmeralda
    {138, 64, 184},  // Purpura Real
    {222, 118, 36}   // Naranja Leon
  };
  return kPal[idx % 6];
}

inline ColorRGB getTileBaseColor(TileType t, int gx, int gz, float timeSec) {
  uint32_t h = hashU32((uint32_t)gx * 73856093U ^ (uint32_t)gz * 19349663U);
  int jitter = ((int)(h & 15U) - 7);
  auto clampC = [&](int v) -> uint8_t { return (uint8_t)std::clamp(v, 0, 255); };
  switch (t) {
    case TILE_GRASS:  return {clampC(90 + jitter), clampC(152 + jitter), clampC(60 + jitter / 2)};
    case TILE_DIRT:   return {clampC(152 + jitter), clampC(114 + jitter), clampC(72 + jitter / 2)};
    case TILE_COBBLE: return {clampC(142 + jitter), clampC(145 + jitter), clampC(152 + jitter)};
    case TILE_SAND:   return {clampC(218 + jitter), clampC(190 + jitter), clampC(126 + jitter / 2)};
    case TILE_SNOW:   return {clampC(226 + jitter / 2), clampC(236 + jitter / 2), clampC(246)};
    case TILE_WATER: {
      int phase = ((int)(timeSec * 5.0f) + gx + gz) & 7;
      int w = (phase < 4 ? phase : 7 - phase) * 4 - 6;
      return {clampC(34 + w), clampC(112 + w), clampC(186 + w)};
    }
  }
  return {90, 152, 60};
}

inline void drawObject3D(const Renderer3D& r, ObjKind kind, const Vec3& pos,
                         uint8_t rotIdx, uint8_t colorIdx, float timeSec, uint8_t tintMode = 0) {
  float rotY = (float)(rotIdx & 3) * 1.5707963f;
  float cy = std::cos(rotY), sy = std::sin(rotY);
  auto lp = [&](float lx, float ly, float lz) -> Vec3 {
    return Renderer3D::rotLocal(pos, lx, ly, lz, cy, sy);
  };

  ColorRGB bannerCol = getPlayerBannerColor(colorIdx);
  ColorRGB stone{174, 176, 182};
  ColorRGB darkStone{114, 118, 126};
  ColorRGB timber{112, 74, 38};
  ColorRGB oakDoor{74, 46, 24};
  ColorRGB plaster{232, 218, 192};
  ColorRGB warmAmber{246, 192, 82};
  ColorRGB thatch{196, 158, 86};
  ColorRGB roofBlue{52, 102, 178};
  ColorRGB woodDeck{158, 112, 62};
  ColorRGB gold{234, 192, 64};
  ColorRGB pineLeaf{36, 94, 46};
  ColorRGB oakLeaf{70, 138, 52};

  switch (kind) {
    case OBJ_NONE: break;

    case OBJ_TOWN_CENTER: {
      r.drawBox(lp(0, 0.08f, 0), 1.38f, 0.16f, 1.38f, rotY, darkStone, tintMode);
      r.drawBox(lp(0, 0.54f, 0), 1.14f, 0.78f, 1.02f, rotY, plaster, tintMode);
      r.drawBox(lp(0, 0.40f, 0.52f), 0.28f, 0.44f, 0.05f, rotY, oakDoor, tintMode);
      r.drawBox(lp(-0.34f, 0.56f, 0.52f), 0.16f, 0.18f, 0.04f, rotY, warmAmber, tintMode);
      r.drawBox(lp( 0.34f, 0.56f, 0.52f), 0.16f, 0.18f, 0.04f, rotY, warmAmber, tintMode);
      r.drawGableRoof(lp(0, 0.93f, 0), 1.26f, 0.56f, 1.12f, rotY, bannerCol, plaster, tintMode);
      r.drawBox(lp(0, 1.49f, 0), 0.10f, 0.08f, 1.14f, rotY, timber, tintMode);
      r.drawBox(lp(-0.36f, 1.02f, -0.22f), 0.36f, 1.16f, 0.36f, rotY, stone, tintMode);
      r.drawPyramid(lp(-0.36f, 1.60f, -0.22f), 0.28f, 0.48f, 4, rotY + 0.785f, bannerCol, tintMode);
      r.drawBox(lp(0.36f, 1.56f, 0), 0.05f, 0.76f, 0.05f, 0.0f, gold, tintMode);
      r.drawBox(lp(0.50f, 1.84f, 0), 0.28f, 0.17f, 0.04f, rotY, bannerCol, tintMode);
      break;
    }

    case OBJ_HOUSE_A: {
      r.drawBox(lp(0, 0.05f, 0), 0.92f, 0.10f, 0.86f, rotY, darkStone, tintMode);
      r.drawBox(lp(0, 0.38f, 0), 0.80f, 0.56f, 0.74f, rotY, plaster, tintMode);
      r.drawBox(lp(0, 0.32f, 0.38f), 0.20f, 0.36f, 0.04f, rotY, oakDoor, tintMode);
      r.drawBox(lp(0.24f, 0.42f, 0.38f), 0.14f, 0.14f, 0.04f, rotY, warmAmber, tintMode);
      r.drawBox(lp(-0.24f, 0.42f, 0.38f), 0.14f, 0.14f, 0.04f, rotY, warmAmber, tintMode);
      r.drawGableRoof(lp(0, 0.66f, 0), 0.92f, 0.44f, 0.84f, rotY, bannerCol, timber, tintMode);
      r.drawBox(lp(0.24f, 0.92f, -0.18f), 0.16f, 0.38f, 0.16f, rotY, darkStone, tintMode);
      break;
    }

    case OBJ_HOUSE_B: {
      r.drawBox(lp(0, 0.05f, 0), 0.96f, 0.10f, 0.94f, rotY, darkStone, tintMode);
      r.drawBox(lp(-0.10f, 0.42f, 0), 0.66f, 0.64f, 0.84f, rotY, plaster, tintMode);
      r.drawBox(lp(-0.10f, 0.32f, 0.43f), 0.18f, 0.36f, 0.04f, rotY, oakDoor, tintMode);
      r.drawBox(lp(-0.10f, 0.56f, 0.43f), 0.16f, 0.14f, 0.04f, rotY, warmAmber, tintMode);
      r.drawGableRoof(lp(-0.10f, 0.74f, 0), 0.78f, 0.44f, 0.92f, rotY, roofBlue, timber, tintMode);
      r.drawBox(lp(0.30f, 0.30f, 0.06f), 0.36f, 0.42f, 0.48f, rotY, {214, 196, 162}, tintMode);
      r.drawGableRoof(lp(0.30f, 0.51f, 0.06f), 0.44f, 0.26f, 0.54f, rotY, bannerCol, plaster, tintMode);
      break;
    }

    case OBJ_MILL: {
      r.drawBox(lp(0, 0.05f, 0), 0.90f, 0.10f, 0.90f, rotY, darkStone, tintMode);
      r.drawCylinder(lp(0, 0.10f, 0), 0.35f, 1.06f, 6, rotY, plaster, tintMode);
      r.drawPyramid(lp(0, 1.16f, 0), 0.42f, 0.44f, 6, rotY, bannerCol, tintMode);
      Vec3 hub = lp(0, 0.96f, 0.39f);
      r.drawBox(hub, 0.12f, 0.12f, 0.14f, rotY, timber, tintMode);
      float spin = timeSec * 1.9f;
      Vec3 rightAxis = {cy, 0.0f, -sy};
      for (int s = 0; s < 4; ++s) {
        float ang = spin + (float)s * 1.5707963f;
        float du = std::cos(ang), dv = std::sin(ang);
        Vec3 sparTip = hub + rightAxis * (du * 0.72f) + Vec3{0, dv * 0.72f, 0};
        Vec3 sparSide = rightAxis * (-dv * 0.03f) + Vec3{0, du * 0.03f, 0};
        r.drawQuad3D(hub - sparSide, sparTip - sparSide, sparTip + sparSide, hub + sparSide, timber, true, tintMode);
        Vec3 sailBase = hub + rightAxis * (du * 0.22f) + Vec3{0, dv * 0.22f, 0};
        Vec3 sailW = rightAxis * (-dv * 0.12f) + Vec3{0, du * 0.12f, 0};
        r.drawQuad3D(sailBase, sparTip, sparTip + sailW, sailBase + sailW, thatch, true, tintMode);
      }
      break;
    }

    case OBJ_MARKET: {
      r.drawBox(lp(0, 0.04f, 0), 1.06f, 0.08f, 1.06f, rotY, darkStone, tintMode);
      r.drawBox(lp(-0.24f, 0.26f, -0.18f), 0.40f, 0.36f, 0.36f, rotY, woodDeck, tintMode);
      r.drawGableRoof(lp(-0.24f, 0.44f, -0.18f), 0.48f, 0.22f, 0.44f, rotY, bannerCol, plaster, tintMode);
      r.drawBox(lp(0.24f, 0.26f, 0.18f), 0.40f, 0.36f, 0.36f, rotY, woodDeck, tintMode);
      r.drawGableRoof(lp(0.24f, 0.44f, 0.18f), 0.48f, 0.22f, 0.44f, rotY, {240, 228, 202}, timber, tintMode);
      r.drawBox(lp(-0.22f, 0.18f, 0.24f), 0.18f, 0.18f, 0.18f, rotY, warmAmber, tintMode);
      r.drawBox(lp(0.22f, 0.18f, -0.24f), 0.18f, 0.18f, 0.18f, rotY, {194, 72, 48}, tintMode);
      break;
    }

    case OBJ_BLACKSMITH: {
      r.drawBox(lp(0, 0.05f, 0), 0.96f, 0.10f, 0.88f, rotY, darkStone, tintMode);
      r.drawBox(lp(-0.08f, 0.34f, 0), 0.72f, 0.48f, 0.68f, rotY, timber, tintMode);
      r.drawGableRoof(lp(-0.08f, 0.58f, 0), 0.84f, 0.34f, 0.76f, rotY, {72, 66, 64}, darkStone, tintMode);
      r.drawBox(lp(0.28f, 0.56f, -0.20f), 0.26f, 0.98f, 0.26f, rotY, darkStone, tintMode);
      r.drawBox(lp(0.28f, 1.07f, -0.20f), 0.16f, 0.08f, 0.16f, rotY, {246, 124, 34}, tintMode);
      r.drawBox(lp(0.26f, 0.18f, 0.22f), 0.22f, 0.14f, 0.14f, rotY, {72, 76, 84}, tintMode);
      break;
    }

    case OBJ_CATHEDRAL: {
      r.drawBox(lp(0, 0.08f, 0), 1.48f, 0.16f, 1.32f, rotY, darkStone, tintMode);
      r.drawBox(lp(0, 0.66f, 0), 1.24f, 1.00f, 0.78f, rotY, {226, 218, 198}, tintMode);
      r.drawBox(lp(0, 0.46f, 0.40f), 0.26f, 0.48f, 0.05f, rotY, oakDoor, tintMode);
      r.drawBox(lp(0, 0.88f, 0.40f), 0.24f, 0.24f, 0.05f, rotY, {126, 198, 248}, tintMode);
      r.drawGableRoof(lp(0, 1.16f, 0), 1.30f, 0.46f, 0.84f, rotY, roofBlue, stone, tintMode);
      for (float sx : {-0.46f, 0.46f}) {
        r.drawBox(lp(sx, 0.96f, 0.36f), 0.30f, 1.48f, 0.30f, rotY, stone, tintMode);
        r.drawPyramid(lp(sx, 1.70f, 0.36f), 0.23f, 0.64f, 4, rotY + 0.785f, gold, tintMode);
      }
      break;
    }

    case OBJ_FOUNTAIN: {
      r.drawCylinder(pos, 0.48f, 0.22f, 8, 0.0f, stone, tintMode);
      r.drawCylinder({pos.x, pos.y + 0.15f, pos.z}, 0.38f, 0.10f, 8, 0.0f, {58, 158, 232}, tintMode);
      r.drawCylinder({pos.x, pos.y + 0.20f, pos.z}, 0.11f, 0.48f, 6, 0.0f, stone, tintMode);
      r.drawBox({pos.x, pos.y + 0.74f, pos.z}, 0.16f, 0.20f, 0.16f, 0.0f, {146, 220, 252}, tintMode);
      break;
    }

    case OBJ_WALL: {
      r.drawBox(lp(0, 0.42f, 0), 1.00f, 0.84f, 0.36f, rotY, stone, tintMode);
      for (int m = -1; m <= 1; ++m) {
        r.drawBox(lp((float)m * 0.34f, 0.92f, 0), 0.20f, 0.18f, 0.38f, rotY, darkStone, tintMode);
      }
      break;
    }

    case OBJ_GATE: {
      r.drawBox(lp(-0.38f, 0.56f, 0), 0.32f, 1.12f, 0.46f, rotY, stone, tintMode);
      r.drawBox(lp( 0.38f, 0.56f, 0), 0.32f, 1.12f, 0.46f, rotY, stone, tintMode);
      r.drawBox(lp(0, 1.02f, 0), 1.04f, 0.28f, 0.42f, rotY, darkStone, tintMode);
      r.drawPyramid(lp(-0.38f, 1.12f, 0), 0.24f, 0.36f, 4, rotY + 0.785f, bannerCol, tintMode);
      r.drawPyramid(lp( 0.38f, 1.12f, 0), 0.24f, 0.36f, 4, rotY + 0.785f, bannerCol, tintMode);
      break;
    }

    case OBJ_TOWER: {
      r.drawCylinder(pos, 0.38f, 1.40f, 6, rotY, stone, tintMode);
      r.drawCylinder({pos.x, pos.y + 1.38f, pos.z}, 0.43f, 0.16f, 6, rotY, darkStone, tintMode);
      r.drawPyramid({pos.x, pos.y + 1.54f, pos.z}, 0.44f, 0.58f, 6, rotY, bannerCol, tintMode);
      break;
    }

    case OBJ_CASTLE: {
      r.drawBox(lp(0, 0.10f, 0), 1.54f, 0.20f, 1.54f, rotY, darkStone, tintMode);
      r.drawBox(lp(0, 0.70f, 0), 1.06f, 1.00f, 1.06f, rotY, stone, tintMode);
      r.drawBox(lp(0, 0.44f, 0.54f), 0.32f, 0.52f, 0.06f, rotY, oakDoor, tintMode);
      r.drawBox(lp(0, 1.32f, 0), 0.54f, 0.56f, 0.54f, rotY, stone, tintMode);
      r.drawPyramid(lp(0, 1.60f, 0), 0.42f, 0.58f, 4, rotY + 0.785f, bannerCol, tintMode);
      for (float sx : {-0.56f, 0.56f}) {
        for (float sz : {-0.56f, 0.56f}) {
          Vec3 tc = lp(sx, 0.18f, sz);
          r.drawCylinder(tc, 0.21f, 1.04f, 4, rotY + 0.785f, darkStone, tintMode);
          r.drawPyramid({tc.x, tc.y + 1.04f, tc.z}, 0.25f, 0.38f, 4, rotY + 0.785f, bannerCol, tintMode);
        }
      }
      break;
    }

    case OBJ_BRIDGE: {
      float bridgeY = WATER_Y + 0.24f;
      float baseY = std::max(pos.y, bridgeY);
      Vec3 bp{pos.x, baseY, pos.z};
      r.drawBox(bp, 0.98f, 0.12f, 0.98f, rotY, woodDeck, tintMode);
      r.drawBox(Renderer3D::rotLocal(bp, -0.43f, 0.14f, 0, cy, sy), 0.08f, 0.24f, 0.96f, rotY, timber, tintMode);
      r.drawBox(Renderer3D::rotLocal(bp,  0.43f, 0.14f, 0, cy, sy), 0.08f, 0.24f, 0.96f, rotY, timber, tintMode);
      break;
    }

    case OBJ_PINE:
    case OBJ_WILD_PINE: {
      r.drawCylinder(pos, 0.09f, 0.44f, 4, 0.0f, timber, tintMode);
      r.drawPyramid({pos.x, pos.y + 0.32f, pos.z}, 0.42f, 0.62f, 5, rotY, pineLeaf, tintMode);
      r.drawPyramid({pos.x, pos.y + 0.72f, pos.z}, 0.31f, 0.56f, 5, rotY + 0.4f, {52, 122, 60}, tintMode);
      break;
    }

    case OBJ_OAK:
    case OBJ_WILD_OAK: {
      r.drawCylinder(pos, 0.10f, 0.48f, 4, 0.0f, timber, tintMode);
      r.drawBox({pos.x, pos.y + 0.70f, pos.z}, 0.62f, 0.46f, 0.62f, rotY + 0.4f, oakLeaf, tintMode);
      r.drawBox({pos.x + 0.10f, pos.y + 0.92f, pos.z - 0.06f}, 0.42f, 0.32f, 0.42f, rotY, {98, 164, 66}, tintMode);
      break;
    }

    case OBJ_PALM:
    case OBJ_WILD_PALM: {
      r.drawCylinder(pos, 0.08f, 0.92f, 4, rotY, {142, 104, 62}, tintMode);
      for (int i = 0; i < 4; ++i) {
        Vec3 tip = lp(kTrigLUT.c4[i] * 0.48f, 0.88f, kTrigLUT.s4[i] * 0.48f);
        r.drawBox(tip, 0.34f, 0.07f, 0.16f, rotY + (float)i * 1.5707963f, {82, 162, 56}, tintMode);
      }
      break;
    }

    case OBJ_ROCKS:
    case OBJ_WILD_ROCK: {
      r.drawPyramid({pos.x - 0.10f, pos.y - 0.04f, pos.z}, 0.30f, 0.36f, 5, rotY, darkStone, tintMode);
      r.drawPyramid({pos.x + 0.16f, pos.y - 0.04f, pos.z + 0.10f}, 0.22f, 0.25f, 4, rotY + 0.5f, stone, tintMode);
      break;
    }

    case OBJ_WILD_BUSH: {
      r.drawBox({pos.x, pos.y + 0.14f, pos.z}, 0.40f, 0.26f, 0.40f, rotY, {60, 126, 52}, tintMode);
      break;
    }

    case OBJ_ORCHARD: {
      r.drawBox(pos, 0.92f, 0.06f, 0.92f, rotY, {128, 88, 48}, tintMode);
      for (int rIdx = -1; rIdx <= 1; ++rIdx) {
        r.drawBox(lp(0, 0.15f, (float)rIdx * 0.26f), 0.78f, 0.18f, 0.14f, rotY, {218, 184, 72}, tintMode);
      }
      break;
    }

    case OBJ_BANNER: {
      r.drawBox({pos.x, pos.y + 0.62f, pos.z}, 0.06f, 1.24f, 0.06f, 0.0f, gold, tintMode);
      r.drawBox(lp(0.20f, 1.04f, 0), 0.38f, 0.24f, 0.04f, rotY, bannerCol, tintMode);
      break;
    }

    case OBJ_BARRACKS: {
      r.drawBox(lp(0, 0.07f, 0), 1.32f, 0.14f, 1.18f, rotY, darkStone, tintMode);
      r.drawBox(lp(0, 0.48f, 0), 1.12f, 0.68f, 0.96f, rotY, stone, tintMode);
      r.drawBox(lp(0, 0.34f, 0.49f), 0.32f, 0.48f, 0.06f, rotY, oakDoor, tintMode);
      r.drawGableRoof(lp(0, 0.82f, 0), 1.22f, 0.46f, 1.06f, rotY, bannerCol, timber, tintMode);
      // Corner battlement pillar + training shield emblem
      r.drawBox(lp(-0.48f, 0.62f, 0.38f), 0.22f, 1.04f, 0.22f, rotY, darkStone, tintMode);
      r.drawBox(lp( 0.48f, 0.62f, 0.38f), 0.22f, 1.04f, 0.22f, rotY, darkStone, tintMode);
      r.drawBox(lp( 0.34f, 0.92f, 0.0f), 0.04f, 0.60f, 0.04f, 0.0f, gold, tintMode);
      r.drawBox(lp( 0.46f, 1.14f, 0.0f), 0.24f, 0.16f, 0.04f, rotY, bannerCol, tintMode);
      break;
    }

    case OBJ_ARCHERY: {
      r.drawBox(lp(0, 0.05f, 0), 1.08f, 0.10f, 0.96f, rotY, darkStone, tintMode);
      r.drawBox(lp(-0.18f, 0.36f, -0.06f), 0.64f, 0.52f, 0.72f, rotY, woodDeck, tintMode);
      r.drawGableRoof(lp(-0.18f, 0.62f, -0.06f), 0.74f, 0.34f, 0.80f, rotY, bannerCol, timber, tintMode);
      // Archery targets beside pavilion
      r.drawCylinder(lp(0.32f, 0.12f, 0.22f), 0.14f, 0.46f, 6, rotY, ColorRGB{212, 184, 102}, tintMode);
      r.drawBox(lp(0.32f, 0.36f, 0.26f), 0.24f, 0.24f, 0.05f, rotY, {218, 44, 38}, tintMode);
      r.drawBox(lp(0.32f, 0.36f, 0.28f), 0.10f, 0.10f, 0.05f, rotY, gold, tintMode);
      break;
    }
  }
}

inline void drawVillager3D(const Renderer3D& r, const Villager& v, float groundY) {
  static const ColorRGB kTunics[6] = {
    {184, 62, 50}, {52, 114, 186}, {204, 158, 52},
    {66, 144, 74}, {136, 76, 158}, {188, 108, 52}
  };
  float cy = std::cos(v.yaw), sy = std::sin(v.yaw);
  float bob = std::fabs(std::sin(v.phase)) * 0.04f;
  Vec3 base{v.x, groundY + bob, v.z};
  r.drawBox({base.x, base.y + 0.09f, base.z}, 0.16f, 0.18f, 0.12f, v.yaw, {82, 62, 44});
  r.drawBox({base.x, base.y + 0.27f, base.z}, 0.20f, 0.22f, 0.15f, v.yaw, kTunics[v.tunicIdx % 6]);
  r.drawBox({base.x, base.y + 0.45f, base.z}, 0.14f, 0.14f, 0.14f, v.yaw, {236, 198, 162});
  Vec3 hatPos = Renderer3D::rotLocal(base, 0, 0.52f, 0, cy, sy);
  r.drawBox(hatPos, 0.20f, 0.05f, 0.20f, v.yaw, {212, 184, 102});
}

inline void drawKingAndHorse3D(const Renderer3D& r, float wx, float groundY, float wz,
                               float yaw, bool mounted, float movePhase, uint8_t bannerColorIdx) {
  float cy = std::cos(yaw), sy = std::sin(yaw);
  auto hp = [&](float lx, float ly, float lz) -> Vec3 {
    return Renderer3D::rotLocal({wx, groundY, wz}, lx, ly, lz, cy, sy);
  };

  float bob = std::fabs(std::sin(movePhase)) * (mounted ? 0.07f : 0.04f);
  ColorRGB bannerCol = getPlayerBannerColor(bannerColorIdx);
  ColorRGB tunicBlue{46, 88, 178};
  ColorRGB steel{188, 194, 206};
  ColorRGB darkIron{68, 72, 80};
  ColorRGB gold{244, 202, 64};
  ColorRGB skin{238, 198, 160};
  ColorRGB leather{92, 54, 28};

  float riderBaseY = bob;

  if (mounted) {
    ColorRGB horseChestnut{128, 72, 38};
    ColorRGB horseDark{54, 34, 20};
    ColorRGB blaze{236, 228, 212};

    r.drawBox(hp(0, 0.56f + bob, 0.00f), 0.34f, 0.32f, 0.68f, yaw, horseChestnut);
    r.drawBox(hp(0, 0.58f + bob, 0.22f), 0.36f, 0.34f, 0.28f, yaw, horseChestnut);
    r.drawBox(hp(0, 0.55f + bob, -0.02f), 0.39f, 0.24f, 0.48f, yaw, bannerCol);
    r.drawBox(hp(0, 0.68f + bob, -0.02f), 0.36f, 0.05f, 0.44f, yaw, gold);
    r.drawBox(hp(0, 0.74f + bob, -0.02f), 0.28f, 0.07f, 0.26f, yaw, leather);

    r.drawOrientedBox(hp(0, 0.80f + bob, 0.34f), 0.19f, 0.38f, 0.20f, 0.62f, yaw, horseChestnut);
    r.drawOrientedBox(hp(0, 0.85f + bob, 0.28f), 0.07f, 0.34f, 0.10f, 0.62f, yaw, horseDark);

    r.drawOrientedBox(hp(0, 0.96f + bob, 0.49f), 0.16f, 0.17f, 0.24f, 0.35f, yaw, horseChestnut);
    r.drawOrientedBox(hp(0, 0.88f + bob, 0.60f), 0.12f, 0.12f, 0.15f, 0.35f, yaw, horseDark);
    r.drawOrientedBox(hp(0, 0.97f + bob, 0.58f), 0.06f, 0.07f, 0.14f, 0.35f, yaw, blaze);
    r.drawBox(hp(-0.06f, 1.07f + bob, 0.43f), 0.04f, 0.09f, 0.05f, yaw, horseChestnut);
    r.drawBox(hp( 0.06f, 1.07f + bob, 0.43f), 0.04f, 0.09f, 0.05f, yaw, horseChestnut);

    r.drawOrientedBox(hp(0, 0.55f + bob, -0.40f), 0.08f, 0.32f, 0.09f, 0.48f, yaw, horseDark);

    float stride = std::sin(movePhase) * 0.22f;
    auto drawLeg = [&](float lx, float lz, float swingAngle) {
      Vec3 legTop = hp(lx, 0.34f + bob, lz);
      r.drawOrientedBox(legTop, 0.09f, 0.30f, 0.09f, swingAngle, yaw, horseChestnut);
      Vec3 hoof = hp(lx, 0.09f + bob * 0.3f, lz - std::sin(swingAngle) * 0.14f);
      r.drawBox(hoof, 0.10f, 0.09f, 0.11f, yaw, horseDark);
    };
    drawLeg(-0.12f,  0.24f,  stride);
    drawLeg( 0.12f,  0.24f, -stride);
    drawLeg(-0.12f, -0.24f, -stride);
    drawLeg( 0.12f, -0.24f,  stride);

    riderBaseY = 0.72f + bob;
  } else {
    float stride = std::sin(movePhase) * 0.10f;
    r.drawBox(hp(-0.07f, 0.14f,  stride), 0.09f, 0.28f, 0.10f, yaw, darkIron);
    r.drawBox(hp( 0.07f, 0.14f, -stride), 0.09f, 0.28f, 0.10f, yaw, darkIron);
    riderBaseY = 0.26f + bob;
  }

  r.drawBox(hp(0, riderBaseY + 0.18f, 0), 0.26f, 0.34f, 0.18f, yaw, tunicBlue);
  r.drawBox(hp(0, riderBaseY + 0.30f, 0), 0.32f, 0.10f, 0.20f, yaw, steel);
  r.drawBox(hp(0, riderBaseY + 0.08f, 0), 0.28f, 0.06f, 0.20f, yaw, gold);
  r.drawOrientedBox(hp(0, riderBaseY + 0.16f, -0.14f), 0.28f, 0.36f, 0.05f, 0.28f, yaw, bannerCol);
  r.drawBox(hp(0, riderBaseY + 0.44f, 0), 0.16f, 0.16f, 0.16f, yaw, skin);
  r.drawBox(hp(0, riderBaseY + 0.54f, 0), 0.19f, 0.07f, 0.19f, yaw, gold);
  r.drawBox(hp(-0.06f, riderBaseY + 0.59f, 0.06f), 0.04f, 0.05f, 0.04f, yaw, gold);
  r.drawBox(hp( 0.06f, riderBaseY + 0.59f, 0.06f), 0.04f, 0.05f, 0.04f, yaw, gold);
  r.drawBox(hp(-0.20f, riderBaseY + 0.20f, 0.08f), 0.05f, 0.26f, 0.22f, yaw, bannerCol);
  r.drawBox(hp(-0.21f, riderBaseY + 0.20f, 0.08f), 0.04f, 0.12f, 0.10f, yaw, gold);
  r.drawOrientedBox(hp(0.20f, riderBaseY + 0.28f, 0.16f), 0.04f, 0.34f, 0.05f, 0.68f, yaw, steel);
  r.drawBox(hp(0.20f, riderBaseY + 0.18f, 0.08f), 0.08f, 0.04f, 0.10f, yaw, gold);
}

inline void drawKingSwordSlash3D(const Renderer3D& r, float wx, float groundY, float wz,
                                   float yaw, float swingTimer);

// 3D teammate / rival King rendering for cross-platform multiplayer (WEB / VITA / 3DS / WIIU)
inline void drawTeammateMarker3D(const Renderer3D& r, const PeerMarker& peer, float groundY, float timeSec) {
  if (!peer.active || peer.aliveState == 2) return; // Spectators are invisible
  static const ColorRGB kPlatCols[4] = {
    {64, 198, 240},  // WEB (cyan)
    {74, 148, 255},  // VITA (royal blue)
    {236, 72, 92},   // 3DS (crimson-rose)
    {88, 212, 118}   // WIIU (emerald)
  };
  ColorRGB col = getPlayerBannerColor(peer.colorIdx);
  ColorRGB platCol = kPlatCols[peer.platform & 3];

  if (peer.aliveState == 1) {
    // Respawning fallen ghost ring
    float pulse = 0.55f + std::sin(timeSec * 6.0f) * 0.25f;
    r.drawBox({peer.x, groundY + 0.08f, peer.z}, pulse, 0.05f, pulse, timeSec * 1.5f, {160, 72, 72}, 1);
    return;
  }

  if (peer.isKing) {
    drawKingAndHorse3D(r, peer.x, groundY, peer.z, peer.yaw, peer.mounted, peer.walkPhase, peer.colorIdx);
    if (peer.swingTimer > 0.0f) {
      drawKingSwordSlash3D(r, peer.x, groundY, peer.z, peer.yaw, peer.swingTimer);
    }
    // Overhead PvP King Health Bar + Platform jewel
    float hpFrac = std::clamp((float)peer.hp / 100.0f, 0.04f, 1.0f);
    float barY = groundY + (peer.mounted ? 1.98f : 1.54f);
    r.drawBox({peer.x, barY, peer.z}, 0.66f, 0.07f, 0.07f, 0.0f, {24, 18, 16});
    r.drawBox({peer.x, barY + 0.01f, peer.z}, 0.62f * hpFrac, 0.06f, 0.08f, 0.0f, col);
    r.drawBox({peer.x, barY + 0.16f, peer.z}, 0.16f, 0.16f, 0.16f, timeSec * 2.0f, platCol);
    return;
  }

  float bob = std::sin(timeSec * 4.0f) * 0.12f;
  r.drawBox({peer.x, groundY + 0.08f, peer.z}, 0.78f, 0.06f, 0.78f, 0.0f, col);
  r.drawBox({peer.x, groundY + 0.78f + bob, peer.z}, 0.07f, 0.90f, 0.07f, 0.0f, {244, 204, 68});
  r.drawBox({peer.x + 0.21f, groundY + 1.08f + bob, peer.z}, 0.38f, 0.22f, 0.05f, timeSec * 1.4f, col);
  // Platform crystal jewel atop the beacon
  r.drawBox({peer.x, groundY + 1.34f + bob, peer.z}, 0.22f, 0.22f, 0.22f, timeSec * 2.0f, platCol);
}

inline void drawSoldier3D(const Renderer3D& r, const Soldier& sd, float groundY, uint8_t localColorIdx) {
  float cy = std::cos(sd.yaw), sy = std::sin(sd.yaw);
  auto hp = [&](float lx, float ly, float lz) -> Vec3 {
    return Renderer3D::rotLocal({sd.x, groundY, sd.z}, lx, ly, lz, cy, sy);
  };
  float bob = std::fabs(std::sin(sd.phase)) * 0.05f;
  uint8_t tint = (sd.hitFlash > 0.0f) ? 2 : 0;
  ColorRGB fCol = getPlayerBannerColor(sd.factionColor);
  ColorRGB steel{174, 182, 194};
  ColorRGB armor = (sd.variant == 2) ? steel : ((sd.variant == 1) ? ColorRGB{86, 102, 74} : ColorRGB{122, 128, 138});
  ColorRGB leather{92, 62, 38};

  float st = std::sin(sd.phase) * 0.12f;
  r.drawBox(hp(-0.07f, 0.13f,  st), 0.08f, 0.26f, 0.09f, sd.yaw, leather, tint);
  r.drawBox(hp( 0.07f, 0.13f, -st), 0.08f, 0.26f, 0.09f, sd.yaw, leather, tint);
  r.drawBox(hp(0, 0.36f + bob, 0), 0.24f, 0.30f, 0.17f, sd.yaw, armor, tint);
  r.drawOrientedBox(hp(0, 0.34f + bob, -0.13f), 0.25f, 0.32f, 0.04f, 0.22f, sd.yaw, fCol, tint);
  r.drawBox(hp(0, 0.58f + bob, 0), 0.16f, 0.16f, 0.16f, sd.yaw, (sd.variant == 1) ? ColorRGB{226, 186, 150} : steel, tint);
  // Faction crest / helmet plume
  r.drawBox(hp(0, 0.69f + bob, 0), 0.07f, 0.08f, 0.12f, sd.yaw, fCol, tint);
  // Shield / off-hand
  r.drawBox(hp(-0.18f, 0.38f + bob, 0.08f), 0.05f, 0.24f, 0.20f, sd.yaw, fCol, tint);
  // Sword / Halberd / Bow
  r.drawOrientedBox(hp(0.18f, 0.44f + bob, 0.15f), 0.04f, (sd.variant == 1) ? 0.28f : 0.38f, 0.06f, 0.60f, sd.yaw,
                    (sd.variant == 1) ? ColorRGB{148, 96, 48} : steel, tint);

  // Floating HP bar above soldier (allied green-gold vs enemy crimson)
  bool isAlly = (sd.factionColor == (localColorIdx % 6));
  float hpFrac = std::clamp((float)sd.hp / (float)std::max<int16_t>(1, sd.maxHp), 0.05f, 1.0f);
  r.drawBox({sd.x, groundY + 0.88f + bob, sd.z}, 0.40f, 0.05f, 0.05f, 0.0f, {24, 20, 18});
  r.drawBox({sd.x, groundY + 0.89f + bob, sd.z}, 0.38f * hpFrac, 0.04f, 0.06f, 0.0f,
            isAlly ? ColorRGB{64, 204, 108} : ColorRGB{226, 52, 46});
}

inline void drawBuildingHpBar3D(const Renderer3D& r, float wx, float groundY, float wz,
                                 uint16_t hp, uint16_t maxHp, uint8_t ownerColorIdx) {
  if (maxHp == 0 || hp >= maxHp) return;
  float frac = std::clamp((float)hp / (float)maxHp, 0.04f, 1.0f);
  ColorRGB fill = getPlayerBannerColor(ownerColorIdx);
  float by = groundY + 1.85f;
  r.drawBox({wx, by, wz}, 0.88f, 0.08f, 0.08f, 0.0f, {20, 18, 16});
  r.drawBox({wx, by + 0.01f, wz}, 0.84f * frac, 0.07f, 0.09f, 0.0f, fill);
}

inline void drawKingSwordSlash3D(const Renderer3D& r, float wx, float groundY, float wz,
                                   float yaw, float swingTimer) {
  if (swingTimer <= 0.0f) return;
  float cy = std::cos(yaw), sy = std::sin(yaw);
  float t = 1.0f - (swingTimer / 0.28f);
  float sweep = -0.9f + t * 1.8f;
  Vec3 arc = Renderer3D::rotLocal({wx, groundY + 0.55f, wz}, std::sin(sweep) * 1.1f, 0.0f, std::cos(sweep) * 1.1f, cy, sy);
  r.drawBox(arc, 0.48f, 0.06f, 0.18f, yaw + sweep, {255, 224, 108});
  r.drawBox({wx, groundY + 0.12f, wz}, 1.95f * (0.4f + t * 0.6f), 0.03f, 1.95f * (0.4f + t * 0.6f), yaw + t * 2.0f, {250, 200, 74});
}

