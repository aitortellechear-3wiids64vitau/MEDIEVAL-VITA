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
      // Fast integer wave shimmer (zero sin() per tile)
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
      // Timber beams + front oak door + warm windows
      r.drawBox(lp(0, 0.40f, 0.52f), 0.28f, 0.44f, 0.05f, rotY, oakDoor, tintMode);
      r.drawBox(lp(-0.34f, 0.56f, 0.52f), 0.16f, 0.18f, 0.04f, rotY, warmAmber, tintMode);
      r.drawBox(lp( 0.34f, 0.56f, 0.52f), 0.16f, 0.18f, 0.04f, rotY, warmAmber, tintMode);
      r.drawGableRoof(lp(0, 0.93f, 0), 1.26f, 0.56f, 1.12f, rotY, bannerCol, plaster, tintMode);
      r.drawBox(lp(0, 1.49f, 0), 0.10f, 0.08f, 1.14f, rotY, timber, tintMode); // roof ridge beam
      // Belltower
      r.drawBox(lp(-0.36f, 1.02f, -0.22f), 0.36f, 1.16f, 0.36f, rotY, stone, tintMode);
      r.drawPyramid(lp(-0.36f, 1.60f, -0.22f), 0.28f, 0.48f, 4, rotY + 0.785f, bannerCol, tintMode);
      // Flagpole + waving banner
      r.drawBox(lp(0.36f, 1.56f, 0), 0.05f, 0.76f, 0.05f, 0.0f, gold, tintMode);
      r.drawBox(lp(0.50f, 1.84f, 0), 0.28f, 0.17f, 0.04f, rotY, bannerCol, tintMode);
      break;
    }

    case OBJ_HOUSE_A: {
      r.drawBox(lp(0, 0.05f, 0), 0.92f, 0.10f, 0.86f, rotY, darkStone, tintMode);
      r.drawBox(lp(0, 0.38f, 0), 0.80f, 0.56f, 0.74f, rotY, plaster, tintMode);
      // Half-timber corner posts + front door + window
      r.drawBox(lp(0, 0.32f, 0.38f), 0.20f, 0.36f, 0.04f, rotY, oakDoor, tintMode);
      r.drawBox(lp(0.24f, 0.42f, 0.38f), 0.14f, 0.14f, 0.04f, rotY, warmAmber, tintMode);
      r.drawBox(lp(-0.24f, 0.42f, 0.38f), 0.14f, 0.14f, 0.04f, rotY, warmAmber, tintMode);
      r.drawGableRoof(lp(0, 0.66f, 0), 0.92f, 0.44f, 0.84f, rotY, bannerCol, timber, tintMode);
      // Stone chimney
      r.drawBox(lp(0.24f, 0.92f, -0.18f), 0.16f, 0.38f, 0.16f, rotY, darkStone, tintMode);
      break;
    }

    case OBJ_HOUSE_B: {
      r.drawBox(lp(0, 0.05f, 0), 0.96f, 0.10f, 0.94f, rotY, darkStone, tintMode);
      r.drawBox(lp(-0.10f, 0.42f, 0), 0.66f, 0.64f, 0.84f, rotY, plaster, tintMode);
      r.drawBox(lp(-0.10f, 0.32f, 0.43f), 0.18f, 0.36f, 0.04f, rotY, oakDoor, tintMode);
      r.drawBox(lp(-0.10f, 0.56f, 0.43f), 0.16f, 0.14f, 0.04f, rotY, warmAmber, tintMode);
      r.drawGableRoof(lp(-0.10f, 0.74f, 0), 0.78f, 0.44f, 0.92f, rotY, roofBlue, timber, tintMode);
      // Side annex
      r.drawBox(lp(0.30f, 0.30f, 0.06f), 0.36f, 0.42f, 0.48f, rotY, {214, 196, 162}, tintMode);
      r.drawGableRoof(lp(0.30f, 0.51f, 0.06f), 0.44f, 0.26f, 0.54f, rotY, bannerCol, plaster, tintMode);
      break;
    }

    case OBJ_MILL: {
      r.drawBox(lp(0, 0.05f, 0), 0.90f, 0.10f, 0.90f, rotY, darkStone, tintMode);
      r.drawCylinder(lp(0, 0.10f, 0), 0.35f, 1.06f, 6, rotY, plaster, tintMode);
      r.drawPyramid(lp(0, 1.16f, 0), 0.42f, 0.44f, 6, rotY, bannerCol, tintMode);
      // Correct front hub using consistent rotLocal (+Z front)!
      Vec3 hub = lp(0, 0.96f, 0.39f);
      r.drawBox(hub, 0.12f, 0.12f, 0.14f, rotY, timber, tintMode);
      float spin = timeSec * 1.9f;
      Vec3 rightAxis = {cy, 0.0f, -sy}; // local +X rotated by rotY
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
      // Merchant crates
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
      // Anvil outside
      r.drawBox(lp(0.26f, 0.18f, 0.22f), 0.22f, 0.14f, 0.14f, rotY, {72, 76, 84}, tintMode);
      break;
    }

    case OBJ_CATHEDRAL: {
      r.drawBox(lp(0, 0.08f, 0), 1.48f, 0.16f, 1.32f, rotY, darkStone, tintMode);
      r.drawBox(lp(0, 0.66f, 0), 1.24f, 1.00f, 0.78f, rotY, {226, 218, 198}, tintMode);
      r.drawBox(lp(0, 0.46f, 0.40f), 0.26f, 0.48f, 0.05f, rotY, oakDoor, tintMode);
      r.drawBox(lp(0, 0.88f, 0.40f), 0.24f, 0.24f, 0.05f, rotY, {126, 198, 248}, tintMode); // Rose window
      r.drawGableRoof(lp(0, 1.16f, 0), 1.30f, 0.46f, 0.84f, rotY, roofBlue, stone, tintMode);
      // Twin spires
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
  // Trousers + tunic + arms + head + straw hat
  r.drawBox({base.x, base.y + 0.09f, base.z}, 0.16f, 0.18f, 0.12f, v.yaw, {82, 62, 44});
  r.drawBox({base.x, base.y + 0.27f, base.z}, 0.20f, 0.22f, 0.15f, v.yaw, kTunics[v.tunicIdx % 6]);
  r.drawBox({base.x, base.y + 0.45f, base.z}, 0.14f, 0.14f, 0.14f, v.yaw, {236, 198, 162});
  Vec3 hatPos = Renderer3D::rotLocal(base, 0, 0.52f, 0, cy, sy);
  r.drawBox(hatPos, 0.20f, 0.05f, 0.20f, v.yaw, {212, 184, 102});
}

// Sculpted low-poly Knight King + Royal Warhorse (consistent right-handed rotLocal coordinates!)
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

    // Sculpted barrel torso + chest
    r.drawBox(hp(0, 0.56f + bob, 0.00f), 0.34f, 0.32f, 0.68f, yaw, horseChestnut);
    r.drawBox(hp(0, 0.58f + bob, 0.22f), 0.36f, 0.34f, 0.28f, yaw, horseChestnut);
    // Royal caparison cloth + gold trim + leather saddle
    r.drawBox(hp(0, 0.55f + bob, -0.02f), 0.39f, 0.24f, 0.48f, yaw, bannerCol);
    r.drawBox(hp(0, 0.68f + bob, -0.02f), 0.36f, 0.05f, 0.44f, yaw, gold);
    r.drawBox(hp(0, 0.74f + bob, -0.02f), 0.28f, 0.07f, 0.26f, yaw, leather);

    // Pitched neck (+40 deg forward) + dark flowing mane
    r.drawOrientedBox(hp(0, 0.80f + bob, 0.34f), 0.19f, 0.38f, 0.20f, 0.62f, yaw, horseChestnut);
    r.drawOrientedBox(hp(0, 0.85f + bob, 0.28f), 0.07f, 0.34f, 0.10f, 0.62f, yaw, horseDark);

    // Sculpted head + tapered snout + white blaze + 2 ears
    r.drawOrientedBox(hp(0, 0.96f + bob, 0.49f), 0.16f, 0.17f, 0.24f, 0.35f, yaw, horseChestnut);
    r.drawOrientedBox(hp(0, 0.88f + bob, 0.60f), 0.12f, 0.12f, 0.15f, 0.35f, yaw, horseDark);
    r.drawOrientedBox(hp(0, 0.97f + bob, 0.58f), 0.06f, 0.07f, 0.14f, 0.35f, yaw, blaze);
    r.drawBox(hp(-0.06f, 1.07f + bob, 0.43f), 0.04f, 0.09f, 0.05f, yaw, horseChestnut);
    r.drawBox(hp( 0.06f, 1.07f + bob, 0.43f), 0.04f, 0.09f, 0.05f, yaw, horseChestnut);

    // Flowing dark tail pitched backward (-Z at bottom)
    r.drawOrientedBox(hp(0, 0.55f + bob, -0.40f), 0.08f, 0.32f, 0.09f, 0.48f, yaw, horseDark);

    // 4 animated legs with dark hooves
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
    // Walking boots / legs when dismounted
    float stride = std::sin(movePhase) * 0.10f;
    r.drawBox(hp(-0.07f, 0.14f,  stride), 0.09f, 0.28f, 0.10f, yaw, darkIron);
    r.drawBox(hp( 0.07f, 0.14f, -stride), 0.09f, 0.28f, 0.10f, yaw, darkIron);
    riderBaseY = 0.26f + bob;
  }

  // The King: Royal tunic + shoulder armor + belt + cape + head + crown + shield & sword!
  r.drawBox(hp(0, riderBaseY + 0.18f, 0), 0.26f, 0.34f, 0.18f, yaw, tunicBlue);
  r.drawBox(hp(0, riderBaseY + 0.30f, 0), 0.32f, 0.10f, 0.20f, yaw, steel); // Pauldrons
  r.drawBox(hp(0, riderBaseY + 0.08f, 0), 0.28f, 0.06f, 0.20f, yaw, gold);  // Royal belt
  // Flowing crimson cape trailing at -Z
  r.drawOrientedBox(hp(0, riderBaseY + 0.16f, -0.14f), 0.28f, 0.36f, 0.05f, 0.28f, yaw, bannerCol);
  // Head & beard trim
  r.drawBox(hp(0, riderBaseY + 0.44f, 0), 0.16f, 0.16f, 0.16f, yaw, skin);
  // Royal Golden Crown with points
  r.drawBox(hp(0, riderBaseY + 0.54f, 0), 0.19f, 0.07f, 0.19f, yaw, gold);
  r.drawBox(hp(-0.06f, riderBaseY + 0.59f, 0.06f), 0.04f, 0.05f, 0.04f, yaw, gold);
  r.drawBox(hp( 0.06f, riderBaseY + 0.59f, 0.06f), 0.04f, 0.05f, 0.04f, yaw, gold);
  // Left Arm: Heraldic Royal Shield
  r.drawBox(hp(-0.20f, riderBaseY + 0.20f, 0.08f), 0.05f, 0.26f, 0.22f, yaw, bannerCol);
  r.drawBox(hp(-0.21f, riderBaseY + 0.20f, 0.08f), 0.04f, 0.12f, 0.10f, yaw, gold);
  // Right Arm: Knight's Broadsword pointing forward-up
  r.drawOrientedBox(hp(0.20f, riderBaseY + 0.28f, 0.16f), 0.04f, 0.34f, 0.05f, 0.68f, yaw, steel);
  r.drawBox(hp(0.20f, riderBaseY + 0.18f, 0.08f), 0.08f, 0.04f, 0.10f, yaw, gold);
}

 
// Military units and combat feedback used by the Vita renderer.
inline void drawBuildingHpBar3D(const Renderer3D& r, float x, float groundY, float z,
                                int hp, int maxHp, uint8_t colorIdx) {
  if (maxHp <= 0) return;
  const float ratio = std::clamp((float)hp / (float)maxHp, 0.0f, 1.0f);
  const float y = groundY + 1.85f;
  const ColorRGB faction = getPlayerBannerColor(colorIdx);
  r.drawBox({x, y, z}, 0.92f, 0.095f, 0.10f, 0.0f, {38, 30, 28});
  if (ratio > 0.0f) {
    r.drawBox({x - 0.46f + 0.46f * ratio, y + 0.012f, z - 0.006f},
              0.90f * ratio, 0.055f, 0.075f, 0.0f,
              ratio > 0.55f ? ColorRGB{72, 196, 86} :
              ratio > 0.25f ? ColorRGB{232, 174, 54} : ColorRGB{218, 66, 54});
  }
  r.drawBox({x, y - 0.065f, z}, 0.12f, 0.035f, 0.035f, 0.0f, faction);
}

inline void drawSoldier3D(const Renderer3D& r, const Soldier& s, float groundY,
                          uint8_t playerColor) {
  const ColorRGB faction = getPlayerBannerColor(s.factionColor);
  const ColorRGB enemyTint = (s.hitFlash > 0.0f) ? ColorRGB{255, 232, 220} : faction;
  const ColorRGB steel{184, 194, 208};
  const ColorRGB darkIron{64, 70, 82};
  const ColorRGB skin{232, 190, 154};
  const float bob = std::fabs(std::sin(s.phase)) * 0.035f;
  const Vec3 base{s.x, groundY + bob, s.z};
  const float yaw = s.yaw;
  const float stride = std::sin(s.phase) * 0.075f;

  r.drawBox({s.x, groundY + 0.045f, s.z}, 0.34f, 0.07f, 0.34f, 0.0f,
            s.factionColor == (playerColor % 6) ? ColorRGB{196, 166, 88} : ColorRGB{92, 54, 42});
  r.drawBox(Renderer3D::rotLocal(base, -0.075f, 0.15f, stride, std::cos(yaw), std::sin(yaw)),
            0.09f, 0.28f, 0.10f, yaw, darkIron);
  r.drawBox(Renderer3D::rotLocal(base, 0.075f, 0.15f, -stride, std::cos(yaw), std::sin(yaw)),
            0.09f, 0.28f, 0.10f, yaw, darkIron);
  r.drawBox({s.x, groundY + 0.37f + bob, s.z}, 0.25f, 0.30f, 0.18f, yaw, enemyTint);
  r.drawBox({s.x, groundY + 0.57f + bob, s.z}, 0.16f, 0.16f, 0.16f, yaw, skin);
  r.drawBox({s.x, groundY + 0.67f + bob, s.z}, 0.20f, 0.055f, 0.20f, yaw, steel);
  r.drawBox(Renderer3D::rotLocal(base, -0.19f, 0.39f, 0.02f, std::cos(yaw), std::sin(yaw)),
            0.075f, 0.24f, 0.075f, yaw, enemyTint);

  if (s.variant == 1) {
    r.drawOrientedBox(Renderer3D::rotLocal(base, 0.20f, 0.42f, 0.16f,
                                           std::cos(yaw), std::sin(yaw)),
                      0.045f, 0.36f, 0.045f, 0.92f, yaw, {126, 82, 42});
    r.drawBox(Renderer3D::rotLocal(base, 0.20f, 0.61f, 0.31f,
                                   std::cos(yaw), std::sin(yaw)),
              0.055f, 0.055f, 0.055f, yaw, {218, 194, 132});
  } else {
    r.drawOrientedBox(Renderer3D::rotLocal(base, 0.20f, 0.43f, 0.12f,
                                           std::cos(yaw), std::sin(yaw)),
                      0.045f, 0.39f, 0.055f, 0.62f, yaw,
                      s.variant == 2 ? ColorRGB{238, 202, 92} : steel);
    r.drawBox(Renderer3D::rotLocal(base, 0.20f, 0.25f, 0.12f,
                                   std::cos(yaw), std::sin(yaw)),
              0.10f, 0.045f, 0.10f, yaw, {136, 94, 48});
  }
  if (s.hp < s.maxHp) drawBuildingHpBar3D(r, s.x, groundY + 0.12f, s.z, s.hp, s.maxHp, s.factionColor);
}

inline void drawKingSwordSlash3D(const Renderer3D& r, float x, float groundY, float z,
                                 float yaw, float swingTimer) {
  if (swingTimer <= 0.0f) return;
  const float progress = std::clamp(swingTimer / 0.28f, 0.0f, 1.0f);
  const float arc = (1.0f - progress) * 1.35f - 0.675f;
  const float slashYaw = yaw + arc;
  const float sx = x + std::sin(slashYaw) * 0.92f;
  const float sz = z + std::cos(slashYaw) * 0.92f;
  const float sy = groundY + 0.88f + (1.0f - progress) * 0.18f;
  r.drawOrientedBox({sx, sy, sz}, 0.075f, 0.075f, 1.02f,
                    -0.20f, slashYaw, {246, 224, 142});
}

// 3D floating teammate beacon for multiplayer.
inline void drawTeammateMarker3D(const Renderer3D& r, const PeerMarker& peer, float groundY, float timeSec) {
  if (!peer.active) return;
  ColorRGB col = getPlayerBannerColor(peer.colorIdx);
  float bob = std::sin(timeSec * 4.0f) * 0.12f;
  r.drawBox({peer.x, groundY + 0.08f, peer.z}, 0.76f, 0.06f, 0.76f, 0.0f, col);
  r.drawBox({peer.x, groundY + 0.78f + bob, peer.z}, 0.06f, 0.85f, 0.06f, 0.0f, {244, 204, 68});
  r.drawBox({peer.x + 0.20f, groundY + 1.06f + bob, peer.z}, 0.36f, 0.22f, 0.04f, timeSec * 1.4f, col);
}
