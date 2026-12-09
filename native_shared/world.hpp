#pragma once
#include "math3d.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>

constexpr int WORLD_SIZE = 384;
constexpr int WORLD_HALF = WORLD_SIZE / 2;
constexpr float ELEV_STEP = 0.28f;
constexpr float WATER_Y = -0.18f;

enum TileType : uint8_t {
  TILE_GRASS = 0,
  TILE_DIRT,
  TILE_COBBLE,
  TILE_SAND,
  TILE_SNOW,
  TILE_WATER
};

enum ObjKind : uint8_t {
  OBJ_NONE = 0,
  OBJ_TOWN_CENTER,
  OBJ_HOUSE_A,
  OBJ_HOUSE_B,
  OBJ_MILL,
  OBJ_MARKET,
  OBJ_BLACKSMITH,
  OBJ_CATHEDRAL,
  OBJ_FOUNTAIN,
  OBJ_WALL,
  OBJ_GATE,
  OBJ_TOWER,
  OBJ_CASTLE,
  OBJ_BRIDGE,
  OBJ_PINE,
  OBJ_OAK,
  OBJ_PALM,
  OBJ_ROCKS,
  OBJ_ORCHARD,
  OBJ_BANNER,
  OBJ_BARRACKS,
  OBJ_ARCHERY,
  OBJ_WILD_PINE,
  OBJ_WILD_OAK,
  OBJ_WILD_PALM,
  OBJ_WILD_ROCK,
  OBJ_WILD_BUSH
};

enum ToolCategory : uint8_t {
  CAT_TERRENO = 0,
  CAT_EDIFICIOS,
  CAT_DEFENSAS,
  CAT_NATURALEZA
};

enum ToolId : uint8_t {
  TOOL_GRASS = 0,
  TOOL_DIRT,
  TOOL_COBBLE,
  TOOL_SAND,
  TOOL_SNOW,
  TOOL_WATER,
  TOOL_ELEV_UP,
  TOOL_ELEV_DOWN,
  TOOL_TOWN_CENTER,
  TOOL_HOUSE_A,
  TOOL_HOUSE_B,
  TOOL_MILL,
  TOOL_MARKET,
  TOOL_BLACKSMITH,
  TOOL_CATHEDRAL,
  TOOL_FOUNTAIN,
  TOOL_WALL,
  TOOL_GATE,
  TOOL_TOWER,
  TOOL_CASTLE,
  TOOL_BRIDGE,
  TOOL_PINE,
  TOOL_OAK,
  TOOL_PALM,
  TOOL_ROCKS,
  TOOL_ORCHARD,
  TOOL_BANNER,
  TOOL_BARRACKS,
  TOOL_ARCHERY,
  TOOL_COUNT
};

struct ToolDef {
  ToolId id;
  ToolCategory cat;
  const char* name;
  const char* shortCode;
  ObjKind obj;
};

inline const ToolDef kTools[TOOL_COUNT] = {
  {TOOL_GRASS,       CAT_TERRENO,    "HIERBA",        "HIE", OBJ_NONE},
  {TOOL_DIRT,        CAT_TERRENO,    "CAMINO TIERRA", "TIE", OBJ_NONE},
  {TOOL_COBBLE,      CAT_TERRENO,    "ADOQUIN",       "ADO", OBJ_NONE},
  {TOOL_SAND,        CAT_TERRENO,    "ARENA",         "ARE", OBJ_NONE},
  {TOOL_SNOW,        CAT_TERRENO,    "NIEVE",         "NIE", OBJ_NONE},
  {TOOL_WATER,       CAT_TERRENO,    "AGUA",          "AGU", OBJ_NONE},
  {TOOL_ELEV_UP,     CAT_TERRENO,    "ELEVAR +",      "EL+", OBJ_NONE},
  {TOOL_ELEV_DOWN,   CAT_TERRENO,    "HUNDIR -",      "HU-", OBJ_NONE},

  {TOOL_TOWN_CENTER, CAT_EDIFICIOS,  "CENTRO URBANO", "CEN", OBJ_TOWN_CENTER},
  {TOOL_HOUSE_A,     CAT_EDIFICIOS,  "CASA SOLAR",    "CSA", OBJ_HOUSE_A},
  {TOOL_HOUSE_B,     CAT_EDIFICIOS,  "CASA DOBLE",    "CSB", OBJ_HOUSE_B},
  {TOOL_MILL,        CAT_EDIFICIOS,  "MOLINO",        "MOL", OBJ_MILL},
  {TOOL_MARKET,      CAT_EDIFICIOS,  "MERCADO",       "MER", OBJ_MARKET},
  {TOOL_BLACKSMITH,  CAT_EDIFICIOS,  "HERRERIA",      "HER", OBJ_BLACKSMITH},
  {TOOL_CATHEDRAL,   CAT_EDIFICIOS,  "CATEDRAL",      "CAT", OBJ_CATHEDRAL},
  {TOOL_FOUNTAIN,    CAT_EDIFICIOS,  "FUENTE REAL",   "FUE", OBJ_FOUNTAIN},

  {TOOL_WALL,        CAT_DEFENSAS,   "MURALLA",       "MUR", OBJ_WALL},
  {TOOL_GATE,        CAT_DEFENSAS,   "PUERTA",        "PUE", OBJ_GATE},
  {TOOL_TOWER,       CAT_DEFENSAS,   "TORRE",         "TOR", OBJ_TOWER},
  {TOOL_CASTLE,      CAT_DEFENSAS,   "CASTILLO",      "CAS", OBJ_CASTLE},
  {TOOL_BRIDGE,      CAT_DEFENSAS,   "PUENTE",        "PNT", OBJ_BRIDGE},
  {TOOL_BARRACKS,    CAT_DEFENSAS,   "CUARTEL",       "CUA", OBJ_BARRACKS},
  {TOOL_ARCHERY,     CAT_DEFENSAS,   "GALERIA TIRO",  "ARQ", OBJ_ARCHERY},

  {TOOL_PINE,        CAT_NATURALEZA, "PINO",          "PIN", OBJ_PINE},
  {TOOL_OAK,         CAT_NATURALEZA, "ROBLE",         "ROB", OBJ_OAK},
  {TOOL_PALM,        CAT_NATURALEZA, "PALMERA",       "PAL", OBJ_PALM},
  {TOOL_ROCKS,       CAT_NATURALEZA, "ROCAS",         "ROC", OBJ_ROCKS},
  {TOOL_ORCHARD,     CAT_NATURALEZA, "HUERTO",        "HUE", OBJ_ORCHARD},
  {TOOL_BANNER,      CAT_NATURALEZA, "ESTANDARTE",    "EST", OBJ_BANNER},
};

inline uint16_t getMaxHpForObj(ObjKind k) {
  switch (k) {
    case OBJ_CASTLE:      return 600;
    case OBJ_CATHEDRAL:   return 500;
    case OBJ_TOWN_CENTER: return 450;
    case OBJ_BARRACKS:    return 320;
    case OBJ_ARCHERY:     return 280;
    case OBJ_TOWER:       return 280;
    case OBJ_WALL:
    case OBJ_GATE:        return 240;
    case OBJ_BLACKSMITH:
    case OBJ_MARKET:
    case OBJ_MILL:        return 200;
    case OBJ_HOUSE_A:
    case OBJ_HOUSE_B:     return 160;
    case OBJ_FOUNTAIN:
    case OBJ_BRIDGE:      return 150;
    case OBJ_NONE:        return 0;
    default:              return 90;
  }
}

inline bool isStructureKind(ObjKind k) {
  return k != OBJ_NONE && k < OBJ_WILD_PINE && k != OBJ_PINE && k != OBJ_OAK && k != OBJ_PALM && k != OBJ_ROCKS;
}

inline bool isMilitarySpawnerKind(ObjKind k) {
  return k == OBJ_BARRACKS || k == OBJ_ARCHERY || k == OBJ_CASTLE;
}

struct City {
  int gx = 0;
  int gz = 0;
  uint8_t colorIdx = 0;
  char name[28]{};
};

struct Villager {
  int homeGx = 0;
  int homeGz = 0;
  float x = 0.0f;
  float z = 0.0f;
  float targetX = 0.0f;
  float targetZ = 0.0f;
  float yaw = 0.0f;
  float phase = 0.0f;
  uint8_t tunicIdx = 0;
  float waitTimer = 0.0f;
};

enum PlatformId : uint8_t {
  PLAT_WEB = 0,
  PLAT_VITA = 1,
  PLAT_3DS = 2,
  PLAT_WIIU = 3
};

enum GameMode : uint8_t {
  MODE_PEACEFUL = 0,
  MODE_COMBAT = 1
};

struct Soldier {
  float x = 0.0f;
  float z = 0.0f;
  float yaw = 0.0f;
  float phase = 0.0f;
  int16_t hp = 55;
  int16_t maxHp = 55;
  float atkCooldown = 0.0f;
  float hitFlash = 0.0f;
  int16_t homeGx = 0;
  int16_t homeGz = 0;
  uint8_t factionColor = 0;
  uint8_t variant = 0; // 0=espada cuartel, 1=arquero/guardia galeria, 2=caballero castillo
};

struct BuildingSlot {
  int16_t gx = 0;
  int16_t gz = 0;
  uint8_t kind = 0;
  uint8_t colorIdx = 0;
  float spawnTimer = 2.0f;
};

struct PeerMarker {
  bool active = false;
  float x = 192.0f;
  float z = 192.0f;
  uint8_t colorIdx = 1;
  bool isKing = false;
  bool mounted = false;
  uint8_t platform = PLAT_VITA;
  uint8_t slot = 0;
  uint8_t hp = 100;
  uint8_t aliveState = 0; // 0=alive, 1=respawning (30s), 2=spectator
  uint8_t respawnSec = 0;
  float yaw = 0.0f;
  float swingTimer = 0.0f;
  float walkPhase = 0.0f;
  float idleTimer = 0.0f;
  char name[16]{};
};

struct KingdomWorld {
  uint8_t tileType[WORLD_SIZE * WORLD_SIZE]{};
  int16_t heightQ[WORLD_SIZE * WORLD_SIZE]{};
  uint8_t objKind[WORLD_SIZE * WORLD_SIZE]{};
  uint8_t objRot[WORLD_SIZE * WORLD_SIZE]{};
  uint8_t objColor[WORLD_SIZE * WORLD_SIZE]{};
  uint8_t objOwnerSlot[WORLD_SIZE * WORLD_SIZE]{};
  uint16_t objHp[WORLD_SIZE * WORLD_SIZE]{};
  uint16_t objMaxHp[WORLD_SIZE * WORLD_SIZE]{};

  std::vector<City> cities;
  std::vector<Villager> villagers;
  std::vector<Soldier> soldiers;
  std::vector<BuildingSlot> structures;
  uint32_t seed = 4219;

  GameMode gameMode = MODE_PEACEFUL;
  int kingHp = 100;
  int kingMaxHp = 100;
  int kingKills = 0;
  float swordSwingTimer = 0.0f;
  float towerFireTimer = 0.0f;
  uint32_t combatRng = 9876543U;

  static inline int idx(int gx, int gz) { return gz * WORLD_SIZE + gx; }
  static inline bool inBounds(int gx, int gz) { return gx >= 0 && gx < WORLD_SIZE && gz >= 0 && gz < WORLD_SIZE; }

  inline float getHeight(int gx, int gz) const {
    gx = std::clamp(gx, 0, WORLD_SIZE - 1);
    gz = std::clamp(gz, 0, WORLD_SIZE - 1);
    return (float)heightQ[idx(gx, gz)] * 0.01f;
  }

  inline void setHeight(int gx, int gz, float h) {
    if (!inBounds(gx, gz)) return;
    int32_t q = (int32_t)std::round(h * 100.0f);
    heightQ[idx(gx, gz)] = (int16_t)std::clamp<int32_t>(q, static_cast<int32_t>(-150), static_cast<int32_t>(1400));
  }

  float sampleSmoothHeight(float wx, float wz) const {
    float fx = std::clamp(wx, 0.0f, (float)(WORLD_SIZE - 2));
    float fz = std::clamp(wz, 0.0f, (float)(WORLD_SIZE - 2));
    int x0 = (int)fx, z0 = (int)fz;
    float tx = fx - x0, tz = fz - z0;
    float h00 = getHeight(x0, z0), h10 = getHeight(x0 + 1, z0);
    float h01 = getHeight(x0, z0 + 1), h11 = getHeight(x0 + 1, z0 + 1);
    float hx0 = h00 + (h10 - h00) * tx;
    float hx1 = h01 + (h11 - h01) * tx;
    return hx0 + (hx1 - hx0) * tz;
  }

  void generateNaturalWorld(uint32_t newSeed) {
    seed = newSeed;
    cities.clear();
    villagers.clear();
    soldiers.clear();
    structures.clear();

    struct Lake { float cx, cz, rx, rz; };
    const Lake lakes[4] = {
      {138.0f + hash2D(1, 2, seed) * 26.0f, 152.0f + hash2D(3, 4, seed) * 24.0f, 15.0f, 12.0f},
      {242.0f + hash2D(5, 6, seed) * 24.0f, 128.0f + hash2D(7, 8, seed) * 24.0f, 13.0f, 10.0f},
      {122.0f + hash2D(9, 1, seed) * 22.0f, 260.0f + hash2D(2, 9, seed) * 24.0f, 12.0f, 14.0f},
      {268.0f + hash2D(4, 7, seed) * 20.0f, 272.0f + hash2D(8, 3, seed) * 18.0f, 10.0f,  9.0f},
    };

    for (int gz = 0; gz < WORLD_SIZE; ++gz) {
      for (int gx = 0; gx < WORLD_SIZE; ++gx) {
        int id = idx(gx, gz);
        objKind[id] = OBJ_NONE;
        objRot[id] = 0;
        objColor[id] = 0;
        objHp[id] = 0;
        objMaxHp[id] = 0;

        float nx = (float)gx / (float)WORLD_SIZE;
        float nz = (float)gz / (float)WORLD_SIZE;

        float base = fbm2((float)gx * 0.016f, (float)gz * 0.016f, seed + 11, 4);
        float detail = fbm2((float)gx * 0.055f, (float)gz * 0.055f, seed + 53, 3);

        float mtnMask = std::max(0.0f, (0.34f - nz) * 2.2f + (0.28f - nx) * 0.7f);
        float ridge = ridged2((float)gx * 0.022f, (float)gz * 0.022f, seed + 101, 4);
        float mountainH = mtnMask > 0.0f ? (ridge * ridge * 6.8f * std::min(1.35f, mtnMask)) : 0.0f;

        float desertWarp = (fbm2((float)gx * 0.018f, (float)gz * 0.018f, seed + 211, 3) - 0.5f) * 0.22f;
        float desertMask = (nz * 0.72f + nx * 0.45f) + desertWarp;

        float h = (base - 0.42f) * 1.65f + (detail - 0.5f) * 0.35f + mountainH;
        float distC = std::hypot((float)gx - 192.0f, (float)gz - 192.0f);
        if (distC < 32.0f) {
          float blend = 1.0f - (distC / 32.0f);
          h = h * (1.0f - blend * 0.65f) + 0.35f * blend * 0.65f;
        }

        float r1z = 178.0f + std::sin((float)gx * 0.028f + 0.5f) * 24.0f + (fbm2((float)gx * 0.02f, 1.0f, seed + 301, 2) - 0.5f) * 14.0f;
        float dR1 = std::fabs((float)gz - r1z);
        float r2x = 148.0f + std::sin((float)gz * 0.032f + 1.4f) * 22.0f;
        float dR2 = (gz < (int)r1z + 4) ? std::fabs((float)gx - r2x) : 99.0f;
        float r3x = 248.0f + std::cos((float)gz * 0.026f) * 19.0f;
        float dR3 = (gz > (int)r1z - 4) ? std::fabs((float)gx - r3x) : 99.0f;

        float minRivDist = std::min({dR1, dR2, dR3});
        bool isWater = false;

        if (minRivDist < 2.6f && h < 3.6f) {
          h = -0.58f;
          isWater = true;
        } else if (minRivDist < 5.2f && h < 3.6f) {
          float bankT = (minRivDist - 2.6f) / 2.6f;
          h = -0.45f * (1.0f - bankT) + h * bankT;
        }

        for (int li = 0; li < 4; ++li) {
          float dx = ((float)gx - lakes[li].cx) / lakes[li].rx;
          float dz = ((float)gz - lakes[li].cz) / lakes[li].rz;
          float w = (fbm2((float)gx * 0.05f, (float)gz * 0.05f, seed + 400 + li * 17, 2) - 0.5f) * 0.35f;
          float d = std::sqrt(dx * dx + dz * dz) + w;
          if (d < 0.85f) {
            h = -0.65f;
            isWater = true;
          } else if (d < 1.15f) {
            float bt = (d - 0.85f) / 0.30f;
            h = std::min(h, -0.45f * (1.0f - bt) + 0.12f * bt);
          }
        }

        TileType tt = TILE_GRASS;
        if (isWater || h < WATER_Y + 0.02f) {
          tt = TILE_WATER;
          if (h > -0.35f) h = -0.48f;
        } else if (h > 3.25f || (nz < 0.25f && h > 1.85f)) {
          tt = TILE_SNOW;
        } else if (desertMask > 0.78f && h < 2.1f) {
          tt = TILE_SAND;
        } else if (minRivDist < 4.3f && desertMask > 0.55f) {
          tt = TILE_SAND;
        } else if (h > 2.25f) {
          tt = TILE_DIRT;
        }

        tileType[id] = tt;
        setHeight(gx, gz, h);

        if (tt != TILE_WATER && distC > 7.5f) {
          float rVal = hash2D(gx, gz, seed + 777);
          float grove = fbm2((float)gx * 0.045f, (float)gz * 0.045f, seed + 888, 2);
          if (tt == TILE_GRASS && h < 2.4f) {
            if (grove > 0.52f && rVal > 0.85f) {
              objKind[id] = (nz < 0.45f || rVal > 0.93f) ? OBJ_WILD_PINE : OBJ_WILD_OAK;
              objRot[id] = (uint8_t)(hashU32((uint32_t)id) & 3);
            } else if (rVal > 0.975f) {
              objKind[id] = OBJ_WILD_BUSH;
            }
          } else if (tt == TILE_SNOW && h < 4.5f && rVal > 0.92f) {
            objKind[id] = OBJ_WILD_PINE;
            objRot[id] = (uint8_t)(hashU32((uint32_t)id) & 3);
          } else if (tt == TILE_SAND && rVal > 0.968f) {
            objKind[id] = (minRivDist < 12.0f || rVal > 0.985f) ? OBJ_WILD_PALM : OBJ_WILD_ROCK;
            objRot[id] = (uint8_t)(hashU32((uint32_t)id) & 3);
          } else if (tt == TILE_DIRT && rVal > 0.945f) {
            objKind[id] = OBJ_WILD_ROCK;
            objRot[id] = (uint8_t)(hashU32((uint32_t)id) & 3);
          }
        }
      }
    }
  }

  void spawnVillagersForHouse(int gx, int gz, uint8_t colorIdx) {
    static constexpr float kAngles[2] = {0.75f, 3.85f};
    for (int i = 0; i < 2; ++i) {
      Villager v;
      v.homeGx = gx;
      v.homeGz = gz;
      float r = 1.6f + 0.6f * (float)i;
      v.x = (float)gx + std::cos(kAngles[i]) * r;
      v.z = (float)gz + std::sin(kAngles[i]) * r;
      v.targetX = v.x;
      v.targetZ = v.z;
      v.yaw = kAngles[i];
      v.phase = (float)i * 3.14f;
      v.tunicIdx = (uint8_t)((colorIdx + i) % 6);
      v.waitTimer = 0.4f + 0.6f * (float)i;
      villagers.push_back(v);
    }
  }

  void removeVillagersAtHouse(int gx, int gz) {
    villagers.erase(
      std::remove_if(villagers.begin(), villagers.end(),
        [&](const Villager& v) { return v.homeGx == gx && v.homeGz == gz; }),
      villagers.end()
    );
  }

  void updateVillagers(float dt) {
    for (size_t i = 0; i < villagers.size(); ++i) {
      Villager& v = villagers[i];
      v.phase += dt * 5.2f;
      if (v.waitTimer > 0.0f) {
        v.waitTimer -= dt;
        continue;
      }
      float dx = v.targetX - v.x;
      float dz = v.targetZ - v.z;
      float d = std::hypot(dx, dz);
      if (d < 0.12f) {
        uint32_t rnd = hashU32((uint32_t)(v.homeGx * 73856093 ^ v.homeGz * 19349663 ^ (int)(v.phase * 100.0f) ^ (int)i * 83492791));
        float ang = ((rnd & 0xFFFFU) / 65535.0f) * 6.2831853f;
        float rad = 1.1f + (((rnd >> 16) & 0xFFFFU) / 65535.0f) * 4.1f;
        float nx = std::clamp((float)v.homeGx + std::cos(ang) * rad, 1.0f, (float)(WORLD_SIZE - 2));
        float nz = std::clamp((float)v.homeGz + std::sin(ang) * rad, 1.0f, (float)(WORLD_SIZE - 2));
        int ngx = (int)std::round(nx), ngz = (int)std::round(nz);
        if (inBounds(ngx, ngz) && tileType[idx(ngx, ngz)] != TILE_WATER) {
          v.targetX = nx;
          v.targetZ = nz;
        } else {
          v.targetX = (float)v.homeGx;
          v.targetZ = (float)v.homeGz;
        }
        v.waitTimer = 0.5f + ((rnd & 255U) / 255.0f) * 1.4f;
      } else {
        float spd = 1.15f * dt;
        float nx = v.x + (dx / d) * spd;
        float nz = v.z + (dz / d) * spd;
        float hx = nx - (float)v.homeGx;
        float hz = nz - (float)v.homeGz;
        float hd = std::hypot(hx, hz);
        if (hd > 5.45f) {
          nx = (float)v.homeGx + (hx / hd) * 5.45f;
          nz = (float)v.homeGz + (hz / hd) * 5.45f;
          v.waitTimer = 0.3f;
        }
        v.x = nx;
        v.z = nz;
        v.yaw = std::atan2(dx, dz);
      }
    }
  }

  bool isBlockedForKing(float wx, float wz, float fromX, float fromZ) const {
    if (wx < 1.5f || wz < 1.5f || wx > (float)(WORLD_SIZE - 2.5f) || wz > (float)(WORLD_SIZE - 2.5f))
      return true;

    int cx = (int)std::round(wx), cz = (int)std::round(wz);
    if (!inBounds(cx, cz)) return true;

    int cid = idx(cx, cz);
    ObjKind centerObj = (ObjKind)objKind[cid];
    if (tileType[cid] == TILE_WATER && centerObj != OBJ_BRIDGE) return true;

    float curH = sampleSmoothHeight(fromX, fromZ);
    float nxtH = sampleSmoothHeight(wx, wz);
    if (std::fabs(nxtH - curH) > 1.05f && centerObj != OBJ_BRIDGE) return true;

    for (int dz = -1; dz <= 1; ++dz) {
      for (int dx = -1; dx <= 1; ++dx) {
        int gx = cx + dx, gz = cz + dz;
        if (!inBounds(gx, gz)) continue;
        ObjKind k = (ObjKind)objKind[idx(gx, gz)];
        if (k == OBJ_NONE || k == OBJ_BRIDGE || k == OBJ_ORCHARD) continue;

        float ox = wx - (float)gx;
        float oz = wz - (float)gz;
        float r = 0.42f;
        if (k == OBJ_CASTLE || k == OBJ_CATHEDRAL || k == OBJ_TOWN_CENTER) r = 0.68f;
        else if (k == OBJ_WILD_BUSH || k == OBJ_BANNER) r = 0.25f;
        else if (k == OBJ_GATE) {
          uint8_t rot = objRot[idx(gx, gz)] & 1;
          float localForward = (rot == 0) ? std::fabs(oz) : std::fabs(ox);
          float localSide    = (rot == 0) ? std::fabs(ox) : std::fabs(oz);
          if (localSide < 0.28f) continue;
          if (localSide < 0.62f && localForward < 0.45f) return true;
          continue;
        }
        if (std::fabs(ox) < r && std::fabs(oz) < r) return true;
      }
    }
    return false;
  }

  void makeCityName(char* out, size_t maxLen) const {
    static const char* kPrefixes[] = {
      "VALLE", "ROCA", "PUERTO", "TORRE", "MONTE", "ALCAZAR", "PRADO", "VILLA"
    };
    static const char* kSuffixes[] = {
      "REAL", "DORADA", "BLANCA", "DEL SOL", "NOBLE", "ALTA", "VERDE", "DEL REY"
    };
    int n = (int)cities.size();
    std::snprintf(out, maxLen, "%s %s", kPrefixes[n % 8], kSuffixes[(n / 2 + n) % 8]);
  }

  void upsertStructureRegistry(int gx, int gz, ObjKind k, uint8_t colorIdx) {
    for (auto& s : structures) {
      if (s.gx == gx && s.gz == gz) {
        s.kind = (uint8_t)k;
        s.colorIdx = colorIdx % 6;
        s.spawnTimer = 1.6f;
        return;
      }
    }
    if (isStructureKind(k)) {
      BuildingSlot bs;
      bs.gx = (int16_t)gx;
      bs.gz = (int16_t)gz;
      bs.kind = (uint8_t)k;
      bs.colorIdx = colorIdx % 6;
      bs.spawnTimer = 1.4f;
      structures.push_back(bs);
    }
  }

  void removeStructureRegistry(int gx, int gz) {
    structures.erase(
      std::remove_if(structures.begin(), structures.end(),
        [&](const BuildingSlot& s) { return s.gx == gx && s.gz == gz; }),
      structures.end()
    );
    soldiers.erase(
      std::remove_if(soldiers.begin(), soldiers.end(),
        [&](const Soldier& s) { return s.homeGx == gx && s.homeGz == gz && s.hp <= 0; }),
      soldiers.end()
    );
  }

  void rebuildBuildingRegistryFromWorld() {
    structures.clear();
    for (int gz = 0; gz < WORLD_SIZE; ++gz) {
      for (int gx = 0; gx < WORLD_SIZE; ++gx) {
        int id = idx(gx, gz);
        ObjKind k = (ObjKind)objKind[id];
        if (k == OBJ_NONE) {
          objHp[id] = 0;
          objMaxHp[id] = 0;
          continue;
        }
        uint16_t mhp = getMaxHpForObj(k);
        objMaxHp[id] = mhp;
        if (objHp[id] == 0 || objHp[id] > mhp) objHp[id] = mhp;
        if (isStructureKind(k)) {
          BuildingSlot bs;
          bs.gx = (int16_t)gx;
          bs.gz = (int16_t)gz;
          bs.kind = (uint8_t)k;
          bs.colorIdx = objColor[id] % 6;
          bs.spawnTimer = 1.8f;
          structures.push_back(bs);
        }
      }
    }
  }

  void clearPlacedObjects() {
    for (int i = 0; i < WORLD_SIZE * WORLD_SIZE; ++i) {
      objKind[i] = OBJ_NONE;
      objHp[i] = 0;
      objMaxHp[i] = 0;
      objOwnerSlot[i] = 0;
    }
    cities.clear();
    villagers.clear();
    soldiers.clear();
    structures.clear();
  }

  int countTownCentersFor(uint8_t slot, uint8_t colorIdx, bool matchSlot) const {
    int count = 0;
    uint8_t cMod = colorIdx % 6;
    for (const auto& c : cities) {
      if (!inBounds(c.gx, c.gz)) continue;
      int id = idx(c.gx, c.gz);
      if (objKind[id] != OBJ_TOWN_CENTER) continue;
      if (matchSlot && objOwnerSlot[id] != 0) {
        if (objOwnerSlot[id] == slot) ++count;
      } else if ((objColor[id] % 6) == cMod) {
        ++count;
      }
    }
    return count;
  }

  bool findFirstTownCenterFor(uint8_t slot, uint8_t colorIdx, bool matchSlot, int& outGx, int& outGz) const {
    uint8_t cMod = colorIdx % 6;
    for (const auto& c : cities) {
      if (!inBounds(c.gx, c.gz)) continue;
      int id = idx(c.gx, c.gz);
      if (objKind[id] != OBJ_TOWN_CENTER) continue;
      bool matches = (matchSlot && objOwnerSlot[id] != 0) ? (objOwnerSlot[id] == slot) : ((objColor[id] % 6) == cMod);
      if (matches) {
        outGx = c.gx;
        outGz = c.gz;
        return true;
      }
    }
    return false;
  }

  void setPlacedObjectRaw(int gx, int gz, ObjKind ok, uint8_t rot, uint8_t colorIdx, uint8_t ownerSlot = 0) {
    if (!inBounds(gx, gz)) return;
    int id = idx(gx, gz);
    if (objKind[id] == OBJ_HOUSE_A || objKind[id] == OBJ_HOUSE_B) removeVillagersAtHouse(gx, gz);
    objKind[id] = ok;
    objRot[id] = rot & 3;
    objColor[id] = colorIdx % 6;
    objOwnerSlot[id] = ownerSlot;
    uint16_t mhp = getMaxHpForObj(ok);
    objMaxHp[id] = mhp;
    objHp[id] = mhp;
    if (ok == OBJ_HOUSE_A || ok == OBJ_HOUSE_B) spawnVillagersForHouse(gx, gz, colorIdx);
    upsertStructureRegistry(gx, gz, ok, colorIdx % 6);
  }

  void applyToolAt(int gx, int gz, ToolId tool, uint8_t rot, uint8_t colorIdx, bool* outFoundedCity = nullptr, uint8_t ownerSlot = 0) {
    if (!inBounds(gx, gz)) return;
    int id = idx(gx, gz);

    if (tool <= TOOL_WATER) {
      tileType[id] = (TileType)tool;
      if (tool == TOOL_WATER) {
        setHeight(gx, gz, -0.52f);
        if (objKind[id] != OBJ_BRIDGE && objKind[id] != OBJ_NONE) {
          demolishAt(gx, gz);
        }
      } else if (getHeight(gx, gz) < 0.0f) {
        setHeight(gx, gz, 0.15f);
      }
      return;
    }

    if (tool == TOOL_ELEV_UP || tool == TOOL_ELEV_DOWN) {
      float delta = (tool == TOOL_ELEV_UP) ? ELEV_STEP : -ELEV_STEP;
      for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
          int nx = gx + dx, nz = gz + dz;
          if (!inBounds(nx, nz)) continue;
          float factor = (dx == 0 && dz == 0) ? 1.0f : 0.45f;
          float nh = getHeight(nx, nz) + delta * factor;
          setHeight(nx, nz, nh);
          int nid = idx(nx, nz);
          if (nh < WATER_Y) tileType[nid] = TILE_WATER;
          else if (tileType[nid] == TILE_WATER) tileType[nid] = TILE_GRASS;
        }
      }
      return;
    }

    ObjKind ok = kTools[tool].obj;
    if (ok == OBJ_NONE) return;
    if (tileType[id] == TILE_WATER && ok != OBJ_BRIDGE) {
      tileType[id] = TILE_GRASS;
      setHeight(gx, gz, 0.18f);
    }

    if (objKind[id] == OBJ_HOUSE_A || objKind[id] == OBJ_HOUSE_B) {
      removeVillagersAtHouse(gx, gz);
    }

    objKind[id] = ok;
    objRot[id] = rot & 3;
    objColor[id] = colorIdx % 6;
    objOwnerSlot[id] = ownerSlot;
    uint16_t mhp = getMaxHpForObj(ok);
    objMaxHp[id] = mhp;
    objHp[id] = mhp;
    upsertStructureRegistry(gx, gz, ok, colorIdx % 6);

    if (ok == OBJ_HOUSE_A || ok == OBJ_HOUSE_B) {
      spawnVillagersForHouse(gx, gz, colorIdx);
    } else if (ok == OBJ_TOWN_CENTER) {
      bool exists = false;
      for (auto& c : cities) {
        if (c.gx == gx && c.gz == gz) { exists = true; c.colorIdx = colorIdx % 6; break; }
      }
      if (!exists) {
        City c;
        c.gx = gx; c.gz = gz;
        c.colorIdx = colorIdx % 6;
        makeCityName(c.name, sizeof(c.name));
        cities.push_back(c);
        if (outFoundedCity) *outFoundedCity = true;
      }
    }
  }

  bool demolishAt(int gx, int gz) {
    if (!inBounds(gx, gz)) return false;
    int id = idx(gx, gz);
    ObjKind k = (ObjKind)objKind[id];
    if (k == OBJ_NONE) return false;
    if (k == OBJ_HOUSE_A || k == OBJ_HOUSE_B) removeVillagersAtHouse(gx, gz);
    else if (k == OBJ_TOWN_CENTER) {
      cities.erase(
        std::remove_if(cities.begin(), cities.end(),
          [&](const City& c) { return c.gx == gx && c.gz == gz; }),
        cities.end()
      );
    }
    removeStructureRegistry(gx, gz);
    objKind[id] = OBJ_NONE;
    objRot[id] = 0;
    objOwnerSlot[id] = 0;
    objHp[id] = 0;
    objMaxHp[id] = 0;
    return true;
  }

  bool damageBuildingAt(int gx, int gz, int dmg, bool& outCollapsed) {
    outCollapsed = false;
    if (!inBounds(gx, gz)) return false;
    int id = idx(gx, gz);
    ObjKind k = (ObjKind)objKind[id];
    if (k == OBJ_NONE) return false;
    if (objMaxHp[id] == 0) {
      objMaxHp[id] = getMaxHpForObj(k);
      objHp[id] = objMaxHp[id];
    }
    if ((int)objHp[id] <= dmg) {
      demolishAt(gx, gz);
      outCollapsed = true;
    } else {
      objHp[id] = (uint16_t)(objHp[id] - dmg);
    }
    return true;
  }

  void setGameMode(GameMode m) {
    gameMode = m;
    if (m == MODE_PEACEFUL) {
      soldiers.clear();
      kingHp = kingMaxHp;
    }
  }

  int kingSwordStrike(float kingX, float kingZ, float kingYaw, uint8_t localColorIdx = 0) {
    (void)kingYaw;
    swordSwingTimer = 0.28f;
    if (gameMode != MODE_COMBAT) return 0;
    int slain = 0;
    int hitAny = 0;
    for (size_t i = 0; i < soldiers.size();) {
      if (soldiers[i].factionColor == (localColorIdx % 6)) { ++i; continue; }
      float dx = soldiers[i].x - kingX;
      float dz = soldiers[i].z - kingZ;
      if (dx * dx + dz * dz <= 2.65f * 2.65f) {
        soldiers[i].hp -= 28;
        soldiers[i].hitFlash = 0.22f;
        float d = std::max(0.1f, std::hypot(dx, dz));
        soldiers[i].x = std::clamp(soldiers[i].x + (dx / d) * 0.65f, 2.0f, (float)(WORLD_SIZE - 3));
        soldiers[i].z = std::clamp(soldiers[i].z + (dz / d) * 0.65f, 2.0f, (float)(WORLD_SIZE - 3));
        ++hitAny;
        if (soldiers[i].hp <= 0) {
          ++slain;
          ++kingKills;
          kingHp = std::min(kingMaxHp, kingHp + 12);
          soldiers[i] = soldiers.back();
          soldiers.pop_back();
          continue;
        }
      }
      ++i;
    }
    // King can also strike nearby hostile buildings!
    int kx = std::clamp((int)std::round(kingX), 1, WORLD_SIZE - 2);
    int kz = std::clamp((int)std::round(kingZ), 1, WORLD_SIZE - 2);
    for (int dz = -2; dz <= 2; ++dz) {
      for (int dx = -2; dx <= 2; ++dx) {
        int gx = kx + dx, gz = kz + dz;
        if (!inBounds(gx, gz)) continue;
        int id = idx(gx, gz);
        ObjKind k = (ObjKind)objKind[id];
        if (!isStructureKind(k) || objColor[id] == (localColorIdx % 6)) continue;
        float distSq = ((float)gx - kingX) * ((float)gx - kingX) + ((float)gz - kingZ) * ((float)gz - kingZ);
        if (distSq <= 2.6f * 2.6f) {
          bool collapsed = false;
          damageBuildingAt(gx, gz, 26, collapsed);
          ++hitAny;
          if (collapsed) { ++slain; ++kingKills; }
        }
      }
    }
    return (slain > 0) ? (slain * 10 + hitAny) : hitAny;
  }

  void updateCombat(float dt, float anchorX, float anchorZ, bool kingActive,
                    uint8_t localColorIdx, bool multiplayerCombatAllowed,
                    bool& outKingHurt, bool& outDefeatedRespawn, bool& outTowerVolley, bool& outBuildingCollapsed) {
    outKingHurt = false;
    outDefeatedRespawn = false;
    outTowerVolley = false;
    outBuildingCollapsed = false;
    if (swordSwingTimer > 0.0f) swordSwingTimer = std::max(0.0f, swordSwingTimer - dt);

    if (gameMode != MODE_COMBAT || !multiplayerCombatAllowed) {
      if (!soldiers.empty()) soldiers.clear();
      return;
    }

    // 1. Spawn soldiers STRICTLY from military buildings (CUARTEL, GALERIA TIRO, CASTILLO)
    for (size_t bi = 0; bi < structures.size(); ++bi) {
      BuildingSlot& bs = structures[bi];
      ObjKind ok = (ObjKind)bs.kind;
      if (!isMilitarySpawnerKind(ok)) continue;
      if ((ObjKind)objKind[idx(bs.gx, bs.gz)] != ok) continue;

      int cap = (ok == OBJ_BARRACKS) ? 3 : 2;
      int activeForHome = 0;
      for (const auto& s : soldiers) {
        if (s.homeGx == bs.gx && s.homeGz == bs.gz) ++activeForHome;
      }
      if (activeForHome >= cap) continue;

      bs.spawnTimer -= dt;
      if (bs.spawnTimer <= 0.0f && soldiers.size() < 42) {
        bs.spawnTimer = (ok == OBJ_CASTLE) ? 7.5f : 5.5f;
        combatRng = combatRng * 1664525U + 1013904223U;
        float ang = ((combatRng & 0xFFFFU) / 65535.0f) * 6.2831853f;
        float sx = std::clamp((float)bs.gx + std::cos(ang) * 1.45f, 2.0f, (float)(WORLD_SIZE - 3));
        float sz = std::clamp((float)bs.gz + std::sin(ang) * 1.45f, 2.0f, (float)(WORLD_SIZE - 3));
        Soldier ns;
        ns.x = sx;
        ns.z = sz;
        ns.yaw = ang;
        ns.homeGx = bs.gx;
        ns.homeGz = bs.gz;
        ns.factionColor = bs.colorIdx % 6;
        ns.variant = (ok == OBJ_ARCHERY) ? 1 : (ok == OBJ_CASTLE ? 2 : 0);
        ns.maxHp = (ns.variant == 2) ? 85 : ((ns.variant == 1) ? 45 : 65);
        ns.hp = ns.maxHp;
        ns.phase = ((combatRng >> 8) & 255) * 0.03f;
        soldiers.push_back(ns);
      }
    }

    // 2. Defensive towers & castles fire ONLY at opposing-faction soldiers
    towerFireTimer -= dt;
    if (towerFireTimer <= 0.0f && !soldiers.empty()) {
      towerFireTimer = 1.35f;
      for (const auto& bs : structures) {
        if (bs.kind != OBJ_TOWER && bs.kind != OBJ_CASTLE) continue;
        float rangeSq = (bs.kind == OBJ_CASTLE) ? (10.5f * 10.5f) : (8.5f * 8.5f);
        for (size_t si = 0; si < soldiers.size(); ++si) {
          if (soldiers[si].factionColor == bs.colorIdx) continue;
          float dx = soldiers[si].x - (float)bs.gx;
          float dz = soldiers[si].z - (float)bs.gz;
          if (dx * dx + dz * dz <= rangeSq) {
            soldiers[si].hp -= (bs.kind == OBJ_CASTLE) ? 18 : 12;
            soldiers[si].hitFlash = 0.22f;
            outTowerVolley = true;
            if (soldiers[si].hp <= 0) {
              if (bs.colorIdx == (localColorIdx % 6)) ++kingKills;
              soldiers[si] = soldiers.back();
              soldiers.pop_back();
            }
            break;
          }
        }
      }
    }

    // 3. Soldier AI: fight opposing soldiers, attack King (if hostile), or besiege enemy buildings until collapse
    for (size_t i = 0; i < soldiers.size(); ++i) {
      Soldier& s = soldiers[i];
      if (s.hitFlash > 0.0f) s.hitFlash = std::max(0.0f, s.hitFlash - dt);
      if (s.atkCooldown > 0.0f) s.atkCooldown = std::max(0.0f, s.atkCooldown - dt);

      int bestEnemyIdx = -1;
      float bestEnemyDist = 1e9f;
      for (size_t j = 0; j < soldiers.size(); ++j) {
        if (i == j || soldiers[j].factionColor == s.factionColor) continue;
        float d = std::hypot(soldiers[j].x - s.x, soldiers[j].z - s.z);
        if (d < bestEnemyDist) { bestEnemyDist = d; bestEnemyIdx = (int)j; }
      }

      bool isHostileToLocal = (s.factionColor != (localColorIdx % 6));
      float kingDist = (kingActive && isHostileToLocal) ? std::hypot(anchorX - s.x, anchorZ - s.z) : 1e9f;

      int bestBldIdx = -1;
      float bestBldDist = 1e9f;
      for (size_t bi = 0; bi < structures.size(); ++bi) {
        const auto& b = structures[bi];
        if (b.colorIdx == s.factionColor) continue;
        if (objKind[idx(b.gx, b.gz)] == OBJ_NONE) continue;
        float d = std::hypot((float)b.gx - s.x, (float)b.gz - s.z);
        if (isMilitarySpawnerKind((ObjKind)b.kind) || b.kind == OBJ_TOWN_CENTER) d *= 0.85f;
        if (d < bestBldDist) { bestBldDist = d; bestBldIdx = (int)bi; }
      }

      // Target arbitration
      enum TargetType { TGT_PATROL, TGT_SOLDIER, TGT_KING, TGT_BUILDING } tgtType = TGT_PATROL;
      float tx = (float)s.homeGx, tz = (float)s.homeGz;
      float atkRange = (s.variant == 1) ? 4.2f : 1.25f;

      if (bestEnemyIdx >= 0 && bestEnemyDist < 22.0f && bestEnemyDist <= kingDist + 2.0f) {
        tgtType = TGT_SOLDIER;
        tx = soldiers[bestEnemyIdx].x;
        tz = soldiers[bestEnemyIdx].z;
      } else if (kingActive && isHostileToLocal && kingDist < 20.0f && (bestBldIdx < 0 || kingDist < bestBldDist + 4.0f)) {
        tgtType = TGT_KING;
        tx = anchorX;
        tz = anchorZ;
      } else if (bestBldIdx >= 0) {
        tgtType = TGT_BUILDING;
        tx = (float)structures[bestBldIdx].gx;
        tz = (float)structures[bestBldIdx].gz;
        atkRange = (s.variant == 1) ? 4.4f : 1.35f;
      } else if (bestEnemyIdx >= 0) {
        tgtType = TGT_SOLDIER;
        tx = soldiers[bestEnemyIdx].x;
        tz = soldiers[bestEnemyIdx].z;
      } else if (kingActive && isHostileToLocal) {
        tgtType = TGT_KING;
        tx = anchorX;
        tz = anchorZ;
      } else {
        // Patrol neatly around own barracks/castle
        float patrolAng = (float)i * 1.9f + s.phase * 0.08f;
        tx = std::clamp((float)s.homeGx + std::cos(patrolAng) * 2.4f, 2.0f, (float)(WORLD_SIZE - 3));
        tz = std::clamp((float)s.homeGz + std::sin(patrolAng) * 2.4f, 2.0f, (float)(WORLD_SIZE - 3));
        atkRange = 0.45f;
      }

      float dx = tx - s.x;
      float dz = tz - s.z;
      float d = std::hypot(dx, dz);
      if (d > atkRange) {
        float baseSp = (s.variant == 1) ? 2.55f : ((s.variant == 2) ? 2.15f : 2.35f);
        float sp = baseSp * dt;
        float nx = s.x + (dx / std::max(0.01f, d)) * sp;
        float nz = s.z + (dz / std::max(0.01f, d)) * sp;
        int ngx = (int)std::round(nx), ngz = (int)std::round(nz);
        if (inBounds(ngx, ngz) && (tileType[idx(ngx, ngz)] != TILE_WATER || objKind[idx(ngx, ngz)] == OBJ_BRIDGE)) {
          s.x = nx; s.z = nz;
        } else {
          // Slight slide around water
          if (inBounds(ngx, (int)std::round(s.z)) && tileType[idx(ngx, (int)std::round(s.z))] != TILE_WATER) s.x = nx;
          if (inBounds((int)std::round(s.x), ngz) && tileType[idx((int)std::round(s.x), ngz)] != TILE_WATER) s.z = nz;
        }
        s.yaw = std::atan2(dx, dz);
        s.phase += dt * 8.5f;
      } else if (tgtType != TGT_PATROL && s.atkCooldown <= 0.0f) {
        s.yaw = std::atan2(dx, dz);
        s.atkCooldown = (s.variant == 1) ? 1.35f : 1.1f;
        int dmg = (s.variant == 2) ? 16 : ((s.variant == 1) ? 11 : 13);

        if (tgtType == TGT_SOLDIER && bestEnemyIdx >= 0 && bestEnemyIdx < (int)soldiers.size()) {
          Soldier& foe = soldiers[bestEnemyIdx];
          foe.hp -= dmg;
          foe.hitFlash = 0.2f;
          if (foe.hp <= 0) {
            if (!isHostileToLocal) ++kingKills;
            size_t deadIdx = (size_t)bestEnemyIdx;
            soldiers[deadIdx] = soldiers.back();
            soldiers.pop_back();
            if (deadIdx < i) --i;
            if (i >= soldiers.size()) break;
          }
        } else if (tgtType == TGT_KING && kingActive && isHostileToLocal) {
          kingHp -= dmg;
          outKingHurt = true;
          if (kingHp <= 0) {
            kingHp = kingMaxHp;
            outDefeatedRespawn = true;
            return;
          }
        } else if (tgtType == TGT_BUILDING && bestBldIdx >= 0 && bestBldIdx < (int)structures.size()) {
          int bgx = structures[bestBldIdx].gx;
          int bgz = structures[bestBldIdx].gz;
          bool collapsed = false;
          damageBuildingAt(bgx, bgz, dmg + 6, collapsed);
          if (collapsed) outBuildingCollapsed = true;
        }
      }
    }
  }
};
