#pragma once
#include "renderer3d.hpp"
#include "world.hpp"
#include <cmath>

inline ColorRGB getPlayerBannerColor(uint8_t idx) {
  static const ColorRGB kPal[6] = {
    {198, 48, 38},   // Rojo Real
    {42, 108, 198},  // Azul Zafiro
    {216, 166, 44},  // Oro Imperial
    {48, 146, 74},   // Verde Esmeralda
    {134, 62, 178},  // Purpura Real
    {216, 114, 34}   // Naranja Leon
  };
  return kPal[idx % 6];
}

inline ColorRGB getTileBaseColor(TileType t, int gx, int gz, float timeSec) {
  uint32_t h = hashU32((uint32_t)gx * 73856093U ^ (uint32_t)gz * 19349663U);
  int jitter = ((int)(h & 15U) - 7);
  auto clampC = [&](int v) -> uint8_t { return (uint8_t)std::clamp(v, 0, 255); };
  switch (t) {
    case TILE_GRASS:  return {clampC(92 + jitter), clampC(148 + jitter), clampC(62 + jitter / 2)};
    case TILE_DIRT:   return {clampC(148 + jitter), clampC(112 + jitter), clampC(72 + jitter / 2)};
    case TILE_COBBLE: return {clampC(138 + jitter), clampC(140 + jitter), clampC(146 + jitter)};
    case TILE_SAND:   return {clampC(214 + jitter), clampC(186 + jitter), clampC(124 + jitter / 2)};
    case TILE_SNOW:   return {clampC(224 + jitter / 2), clampC(234 + jitter / 2), clampC(244)};
    case TILE_WATER: {
      float wave = std::sin(timeSec * 2.2f + (float)gx * 0.6f + (float)gz * 0.4f) * 10.0f;
      return {clampC(36 + (int)wave), clampC(108 + (int)wave), clampC(178 + (int)wave)};
    }
  }
  return {92, 148, 62};
}

inline void drawObject3D(const Renderer3D& r, ObjKind kind, const Vec3& pos,
                         uint8_t rotIdx, uint8_t colorIdx, float timeSec, uint8_t tintMode = 0) {
  float rotY = (float)(rotIdx & 3) * 1.5707963f;
  ColorRGB bannerCol = getPlayerBannerColor(colorIdx);
  ColorRGB stone{166, 166, 170};
  ColorRGB darkStone{114, 118, 124};
  ColorRGB timber{116, 78, 42};
  ColorRGB plaster{224, 210, 184};
  ColorRGB thatch{188, 152, 82};
  ColorRGB roofBlue{52, 98, 168};
  ColorRGB woodDeck{154, 108, 60};
  ColorRGB pineLeaf{38, 92, 46};
  ColorRGB oakLeaf{72, 134, 52};

  switch (kind) {
    case OBJ_NONE: break;

    case OBJ_TOWN_CENTER: {
      r.drawBox({pos.x, pos.y + 0.08f, pos.z}, 1.38f, 0.16f, 1.38f, rotY, darkStone, tintMode);
      r.drawBox({pos.x, pos.y + 0.56f, pos.z}, 1.15f, 0.80f, 1.05f, rotY, plaster, tintMode);
      r.drawGableRoof({pos.x, pos.y + 0.96f, pos.z}, 1.24f, 0.55f, 1.14f, rotY, bannerCol, plaster, tintMode);
      // Bell tower
      r.drawBox({pos.x - 0.36f, pos.y + 1.05f, pos.z - 0.25f}, 0.34f, 1.15f, 0.34f, rotY, stone, tintMode);
      r.drawPyramid({pos.x - 0.36f, pos.y + 1.62f, pos.z - 0.25f}, 0.28f, 0.45f, 4, rotY + 0.785f, bannerCol, tintMode);
      // Gold flagpole
      r.drawBox({pos.x + 0.36f, pos.y + 1.55f, pos.z}, 0.05f, 0.75f, 0.05f, 0.0f, {220, 180, 62}, tintMode);
      r.drawBox({pos.x + 0.50f, pos.y + 1.82f, pos.z}, 0.26f, 0.16f, 0.04f, 0.0f, bannerCol, tintMode);
      break;
    }

    case OBJ_HOUSE_A: {
      r.drawBox({pos.x, pos.y + 0.05f, pos.z}, 0.88f, 0.10f, 0.82f, rotY, darkStone, tintMode);
      r.drawBox({pos.x, pos.y + 0.38f, pos.z}, 0.78f, 0.56f, 0.72f, rotY, plaster, tintMode);
      r.drawGableRoof({pos.x, pos.y + 0.66f, pos.z}, 0.88f, 0.42f, 0.80f, rotY, bannerCol, timber, tintMode);
      break;
    }

    case OBJ_HOUSE_B: {
      r.drawBox({pos.x, pos.y + 0.05f, pos.z}, 0.94f, 0.10f, 0.94f, rotY, darkStone, tintMode);
      r.drawBox({pos.x - 0.10f, pos.y + 0.40f, pos.z}, 0.66f, 0.62f, 0.84f, rotY, plaster, tintMode);
      r.drawGableRoof({pos.x - 0.10f, pos.y + 0.71f, pos.z}, 0.76f, 0.44f, 0.90f, rotY, roofBlue, timber, tintMode);
      r.drawBox({pos.x + 0.28f, pos.y + 0.30f, pos.z + 0.08f}, 0.34f, 0.42f, 0.46f, rotY, {206, 188, 152}, tintMode);
      r.drawGableRoof({pos.x + 0.28f, pos.y + 0.51f, pos.z + 0.08f}, 0.40f, 0.24f, 0.52f, rotY, bannerCol, plaster, tintMode);
      break;
    }

    case OBJ_MILL: {
      r.drawBox({pos.x, pos.y + 0.05f, pos.z}, 0.88f, 0.10f, 0.88f, rotY, darkStone, tintMode);
      r.drawCylinder({pos.x, pos.y + 0.10f, pos.z}, 0.34f, 1.05f, 6, rotY, plaster, tintMode);
      r.drawPyramid({pos.x, pos.y + 1.15f, pos.z}, 0.40f, 0.42f, 6, rotY, bannerCol, tintMode);
      // Animated spinning sails facing rotY
      float cs = std::cos(rotY), sn = std::sin(rotY);
      Vec3 hub{pos.x + sn * 0.38f, pos.y + 0.98f, pos.z + cs * 0.38f};
      r.drawBox(hub, 0.10f, 0.10f, 0.10f, rotY, timber, tintMode);
      float spin = timeSec * 1.9f;
      for (int s = 0; s < 4; ++s) {
        float ang = spin + (float)s * 1.5707963f;
        float du = std::cos(ang), dv = std::sin(ang);
        // Local offset perpendicular to facing direction (cs, -sn) and up (0,1,0)
        Vec3 right{cs, 0.0f, -sn};
        Vec3 pMid = hub + right * (du * 0.36f) + Vec3{0, dv * 0.36f, 0};
        Vec3 pTip = hub + right * (du * 0.70f) + Vec3{0, dv * 0.70f, 0};
        Vec3 side = right * (-dv * 0.09f) + Vec3{0, du * 0.09f, 0};
        r.drawQuad3D(pMid - side, pTip - side, pTip + side, pMid + side, thatch, true, tintMode);
      }
      break;
    }

    case OBJ_MARKET: {
      r.drawBox({pos.x, pos.y + 0.04f, pos.z}, 1.05f, 0.08f, 1.05f, rotY, darkStone, tintMode);
      r.drawBox({pos.x - 0.24f, pos.y + 0.28f, pos.z - 0.16f}, 0.38f, 0.40f, 0.36f, rotY, woodDeck, tintMode);
      r.drawGableRoof({pos.x - 0.24f, pos.y + 0.48f, pos.z - 0.16f}, 0.46f, 0.20f, 0.44f, rotY, bannerCol, plaster, tintMode);
      r.drawBox({pos.x + 0.24f, pos.y + 0.28f, pos.z + 0.16f}, 0.38f, 0.40f, 0.36f, rotY, woodDeck, tintMode);
      r.drawGableRoof({pos.x + 0.24f, pos.y + 0.48f, pos.z + 0.16f}, 0.46f, 0.20f, 0.44f, rotY, {236, 224, 198}, timber, tintMode);
      break;
    }

    case OBJ_BLACKSMITH: {
      r.drawBox({pos.x, pos.y + 0.05f, pos.z}, 0.94f, 0.10f, 0.88f, rotY, darkStone, tintMode);
      r.drawBox({pos.x - 0.06f, pos.y + 0.34f, pos.z}, 0.74f, 0.50f, 0.68f, rotY, timber, tintMode);
      r.drawGableRoof({pos.x - 0.06f, pos.y + 0.59f, pos.z}, 0.84f, 0.34f, 0.74f, rotY, {72, 66, 64}, darkStone, tintMode);
      // Forge chimney + glowing ember top
      r.drawBox({pos.x + 0.28f, pos.y + 0.56f, pos.z - 0.20f}, 0.24f, 0.98f, 0.24f, rotY, darkStone, tintMode);
      r.drawBox({pos.x + 0.28f, pos.y + 1.07f, pos.z - 0.20f}, 0.16f, 0.08f, 0.16f, rotY, {244, 118, 34}, tintMode);
      break;
    }

    case OBJ_CATHEDRAL: {
      r.drawBox({pos.x, pos.y + 0.08f, pos.z}, 1.48f, 0.16f, 1.30f, rotY, darkStone, tintMode);
      r.drawBox({pos.x, pos.y + 0.66f, pos.z}, 1.24f, 1.00f, 0.78f, rotY, {218, 210, 192}, tintMode);
      r.drawGableRoof({pos.x, pos.y + 1.16f, pos.z}, 1.30f, 0.45f, 0.84f, rotY, roofBlue, stone, tintMode);
      // Twin spires
      r.drawBox({pos.x - 0.46f, pos.y + 0.95f, pos.z + 0.36f}, 0.28f, 1.45f, 0.28f, rotY, stone, tintMode);
      r.drawPyramid({pos.x - 0.46f, pos.y + 1.68f, pos.z + 0.36f}, 0.22f, 0.62f, 4, rotY + 0.785f, {218, 174, 52}, tintMode);
      r.drawBox({pos.x + 0.46f, pos.y + 0.95f, pos.z + 0.36f}, 0.28f, 1.45f, 0.28f, rotY, stone, tintMode);
      r.drawPyramid({pos.x + 0.46f, pos.y + 1.68f, pos.z + 0.36f}, 0.22f, 0.62f, 4, rotY + 0.785f, {218, 174, 52}, tintMode);
      break;
    }

    case OBJ_FOUNTAIN: {
      r.drawCylinder({pos.x, pos.y, pos.z}, 0.46f, 0.22f, 8, 0.0f, stone, tintMode);
      r.drawCylinder({pos.x, pos.y + 0.14f, pos.z}, 0.36f, 0.10f, 8, 0.0f, {58, 152, 224}, tintMode);
      r.drawCylinder({pos.x, pos.y + 0.20f, pos.z}, 0.10f, 0.46f, 6, 0.0f, stone, tintMode);
      r.drawBox({pos.x, pos.y + 0.72f, pos.z}, 0.14f, 0.18f, 0.14f, 0.0f, {132, 212, 248}, tintMode);
      break;
    }

    case OBJ_WALL: {
      r.drawBox({pos.x, pos.y + 0.42f, pos.z}, 1.00f, 0.84f, 0.34f, rotY, stone, tintMode);
      // Crenellations
      float cs = std::cos(rotY), sn = std::sin(rotY);
      for (int m = -1; m <= 1; ++m) {
        float lx = (float)m * 0.34f;
        r.drawBox({pos.x + lx * cs, pos.y + 0.92f, pos.z + lx * sn}, 0.20f, 0.18f, 0.36f, rotY, darkStone, tintMode);
      }
      break;
    }

    case OBJ_GATE: {
      float cs = std::cos(rotY), sn = std::sin(rotY);
      // Left & right gatehouse pillars leaving middle clear so King can ride through!
      r.drawBox({pos.x - 0.38f * cs, pos.y + 0.56f, pos.z - 0.38f * sn}, 0.32f, 1.12f, 0.44f, rotY, stone, tintMode);
      r.drawBox({pos.x + 0.38f * cs, pos.y + 0.56f, pos.z + 0.38f * sn}, 0.32f, 1.12f, 0.44f, rotY, stone, tintMode);
      r.drawBox({pos.x, pos.y + 1.02f, pos.z}, 1.04f, 0.28f, 0.42f, rotY, darkStone, tintMode);
      r.drawPyramid({pos.x - 0.38f * cs, pos.y + 1.12f, pos.z - 0.38f * sn}, 0.24f, 0.34f, 4, rotY + 0.785f, bannerCol, tintMode);
      r.drawPyramid({pos.x + 0.38f * cs, pos.y + 1.12f, pos.z + 0.38f * sn}, 0.24f, 0.34f, 4, rotY + 0.785f, bannerCol, tintMode);
      break;
    }

    case OBJ_TOWER: {
      r.drawCylinder({pos.x, pos.y, pos.z}, 0.38f, 1.40f, 6, rotY, stone, tintMode);
      r.drawCylinder({pos.x, pos.y + 1.38f, pos.z}, 0.43f, 0.16f, 6, rotY, darkStone, tintMode);
      r.drawPyramid({pos.x, pos.y + 1.54f, pos.z}, 0.44f, 0.58f, 6, rotY, bannerCol, tintMode);
      break;
    }

    case OBJ_CASTLE: {
      r.drawBox({pos.x, pos.y + 0.10f, pos.z}, 1.52f, 0.20f, 1.52f, rotY, darkStone, tintMode);
      r.drawBox({pos.x, pos.y + 0.70f, pos.z}, 1.05f, 1.00f, 1.05f, rotY, stone, tintMode);
      r.drawBox({pos.x, pos.y + 1.30f, pos.z}, 0.54f, 0.55f, 0.54f, rotY, stone, tintMode);
      r.drawPyramid({pos.x, pos.y + 1.58f, pos.z}, 0.40f, 0.56f, 4, rotY + 0.785f, bannerCol, tintMode);
      // 4 corner turrets
      for (int sx : {-1, 1}) {
        for (int sz : {-1, 1}) {
          Vec3 tc{pos.x + (float)sx * 0.56f, pos.y + 0.18f, pos.z + (float)sz * 0.56f};
          r.drawCylinder(tc, 0.20f, 1.02f, 4, rotY + 0.785f, darkStone, tintMode);
          r.drawPyramid({tc.x, tc.y + 1.02f, tc.z}, 0.24f, 0.36f, 4, rotY + 0.785f, bannerCol, tintMode);
        }
      }
      break;
    }

    case OBJ_BRIDGE: {
      float bridgeY = WATER_Y + 0.22f;
      float baseY = std::max(pos.y, bridgeY);
      r.drawBox({pos.x, baseY, pos.z}, 0.98f, 0.12f, 0.98f, rotY, woodDeck, tintMode);
      float cs = std::cos(rotY), sn = std::sin(rotY);
      r.drawBox({pos.x - 0.42f * cs, baseY + 0.14f, pos.z - 0.42f * sn}, 0.08f, 0.22f, 0.96f, rotY, timber, tintMode);
      r.drawBox({pos.x + 0.42f * cs, baseY + 0.14f, pos.z + 0.42f * sn}, 0.08f, 0.22f, 0.96f, rotY, timber, tintMode);
      break;
    }

    case OBJ_PINE:
    case OBJ_WILD_PINE: {
      r.drawCylinder({pos.x, pos.y, pos.z}, 0.09f, 0.46f, 4, 0.0f, timber, tintMode);
      r.drawPyramid({pos.x, pos.y + 0.32f, pos.z}, 0.42f, 0.65f, 5, rotY, pineLeaf, tintMode);
      r.drawPyramid({pos.x, pos.y + 0.68f, pos.z}, 0.33f, 0.58f, 5, rotY + 0.4f, {48, 114, 56}, tintMode);
      r.drawPyramid({pos.x, pos.y + 1.02f, pos.z}, 0.22f, 0.46f, 5, rotY + 0.8f, {58, 132, 66}, tintMode);
      break;
    }

    case OBJ_OAK:
    case OBJ_WILD_OAK: {
      r.drawCylinder({pos.x, pos.y, pos.z}, 0.11f, 0.48f, 5, 0.0f, timber, tintMode);
      r.drawBox({pos.x, pos.y + 0.68f, pos.z}, 0.62f, 0.46f, 0.62f, rotY + 0.4f, oakLeaf, tintMode);
      r.drawBox({pos.x + 0.14f, pos.y + 0.88f, pos.z - 0.08f}, 0.44f, 0.36f, 0.44f, rotY, {94, 158, 64}, tintMode);
      break;
    }

    case OBJ_PALM:
    case OBJ_WILD_PALM: {
      r.drawCylinder({pos.x, pos.y, pos.z}, 0.08f, 0.92f, 4, rotY, {138, 102, 62}, tintMode);
      for (int i = 0; i < 4; ++i) {
        float ang = rotY + (float)i * 1.5707963f;
        Vec3 tip{pos.x + std::cos(ang) * 0.54f, pos.y + 0.86f, pos.z + std::sin(ang) * 0.54f};
        r.drawBox(tip, 0.34f, 0.07f, 0.16f, -ang, {76, 152, 54}, tintMode);
      }
      break;
    }

    case OBJ_ROCKS:
    case OBJ_WILD_ROCK: {
      r.drawPyramid({pos.x - 0.12f, pos.y - 0.04f, pos.z}, 0.30f, 0.36f, 5, rotY, darkStone, tintMode);
      r.drawPyramid({pos.x + 0.18f, pos.y - 0.04f, pos.z + 0.12f}, 0.22f, 0.25f, 4, rotY + 0.5f, stone, tintMode);
      break;
    }

    case OBJ_WILD_BUSH: {
      r.drawBox({pos.x, pos.y + 0.14f, pos.z}, 0.42f, 0.28f, 0.42f, rotY, {58, 122, 50}, tintMode);
      break;
    }

    case OBJ_ORCHARD: {
      r.drawBox({pos.x, pos.y + 0.04f, pos.z}, 0.92f, 0.06f, 0.92f, rotY, {126, 86, 48}, tintMode);
      for (int rIdx = -1; rIdx <= 1; ++rIdx) {
        r.drawBox({pos.x, pos.y + 0.16f, pos.z + (float)rIdx * 0.26f}, 0.78f, 0.18f, 0.14f, 0.0f, {212, 180, 74}, tintMode);
      }
      break;
    }

    case OBJ_BANNER: {
      r.drawBox({pos.x, pos.y + 0.62f, pos.z}, 0.06f, 1.24f, 0.06f, 0.0f, {216, 178, 62}, tintMode);
      float sway = std::sin(timeSec * 3.8f + pos.x) * 0.06f;
      r.drawBox({pos.x + 0.20f, pos.y + 1.04f, pos.z + sway}, 0.38f, 0.24f, 0.04f, 0.0f, bannerCol, tintMode);
      break;
    }
  }
}

inline void drawVillager3D(const Renderer3D& r, const Villager& v, float groundY) {
  static const ColorRGB kTunics[6] = {
    {174, 58, 48}, {52, 108, 176}, {198, 152, 52},
    {64, 138, 72}, {132, 74, 152}, {182, 104, 52}
  };
  float bob = std::fabs(std::sin(v.phase)) * 0.05f;
  // Body tunic
  r.drawBox({v.x, groundY + 0.18f + bob, v.z}, 0.18f, 0.28f, 0.14f, v.yaw, kTunics[v.tunicIdx % 6]);
  // Head
  r.drawBox({v.x, groundY + 0.39f + bob, v.z}, 0.13f, 0.13f, 0.13f, v.yaw, {234, 194, 158});
}

inline void drawKingAndHorse3D(const Renderer3D& r, float wx, float groundY, float wz,
                               float yaw, bool mounted, float movePhase) {
  float cs = std::cos(yaw), sn = std::sin(yaw);
  float bob = std::fabs(std::sin(movePhase)) * (mounted ? 0.09f : 0.05f);
  float riderY = groundY;

  if (mounted) {
    // Royal Warhorse
    ColorRGB horseBrown{116, 68, 38};
    ColorRGB horseMane{42, 28, 18};
    ColorRGB caparison{186, 40, 34};
    ColorRGB gold{234, 192, 68};

    r.drawBox({wx, groundY + 0.42f + bob, wz}, 0.34f, 0.32f, 0.72f, yaw, horseBrown);
    r.drawBox({wx, groundY + 0.44f + bob, wz}, 0.38f, 0.22f, 0.50f, yaw, caparison);
    r.drawBox({wx, groundY + 0.57f + bob, wz}, 0.28f, 0.06f, 0.30f, yaw, gold);
    // Neck + Head
    r.drawBox({wx + sn * 0.32f, groundY + 0.64f + bob, wz + cs * 0.32f}, 0.18f, 0.30f, 0.20f, yaw, horseBrown);
    r.drawBox({wx + sn * 0.44f, groundY + 0.74f + bob, wz + cs * 0.44f}, 0.16f, 0.16f, 0.28f, yaw, horseMane);
    // 4 animated legs
    float stride = std::sin(movePhase) * 0.10f;
    r.drawBox({wx - cs * 0.12f + sn * (0.24f + stride), groundY + 0.15f, wz + sn * 0.12f + cs * (0.24f + stride)}, 0.09f, 0.30f, 0.09f, yaw, horseMane);
    r.drawBox({wx + cs * 0.12f + sn * (0.24f - stride), groundY + 0.15f, wz - sn * 0.12f + cs * (0.24f - stride)}, 0.09f, 0.30f, 0.09f, yaw, horseMane);
    r.drawBox({wx - cs * 0.12f - sn * (0.24f - stride), groundY + 0.15f, wz + sn * 0.12f - cs * (0.24f - stride)}, 0.09f, 0.30f, 0.09f, yaw, horseMane);
    r.drawBox({wx + cs * 0.12f - sn * (0.24f + stride), groundY + 0.15f, wz - sn * 0.12f - cs * (0.24f + stride)}, 0.09f, 0.30f, 0.09f, yaw, horseMane);
    riderY = groundY + 0.46f + bob;
  } else {
    riderY = groundY + bob;
  }

  // The King: Royal blue tunic + scarlet cape + golden crown!
  r.drawBox({wx, riderY + 0.28f, wz}, 0.24f, 0.34f, 0.18f, yaw, {48, 86, 168});
  r.drawBox({wx - sn * 0.11f, riderY + 0.24f, wz - cs * 0.11f}, 0.26f, 0.32f, 0.06f, yaw, {188, 38, 34});
  r.drawBox({wx, riderY + 0.54f, wz}, 0.16f, 0.16f, 0.16f, yaw, {236, 198, 162});
  r.drawBox({wx, riderY + 0.66f, wz}, 0.19f, 0.08f, 0.19f, yaw, {242, 198, 56});
}
