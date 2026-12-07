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
  // Wild flora (generated naturally, demolishable in circle mode)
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

  {TOOL_PINE,        CAT_NATURALEZA, "PINO",          "PIN", OBJ_PINE},
  {TOOL_OAK,         CAT_NATURALEZA, "ROBLE",         "ROB", OBJ_OAK},
  {TOOL_PALM,        CAT_NATURALEZA, "PALMERA",       "PAL", OBJ_PALM},
  {TOOL_ROCKS,       CAT_NATURALEZA, "ROCAS",         "ROC", OBJ_ROCKS},
  {TOOL_ORCHARD,     CAT_NATURALEZA, "HUERTO",        "HUE", OBJ_ORCHARD},
  {TOOL_BANNER,      CAT_NATURALEZA, "ESTANDARTE",    "EST", OBJ_BANNER},
};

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

struct PeerMarker {
  bool active = false;
  float x = 192.0f;
  float z = 192.0f;
  uint8_t colorIdx = 1;
  bool isKing = false;
  char name[16]{};
};

struct KingdomWorld {
  uint8_t tileType[WORLD_SIZE * WORLD_SIZE]{};
  int16_t heightQ[WORLD_SIZE * WORLD_SIZE]{}; // height in cm (height = heightQ * 0.01f)
  uint8_t objKind[WORLD_SIZE * WORLD_SIZE]{};
  uint8_t objRot[WORLD_SIZE * WORLD_SIZE]{};
  uint8_t objColor[WORLD_SIZE * WORLD_SIZE]{};

  std::vector<City> cities;
  std::vector<Villager> villagers;
  uint32_t seed = 4219;

  static inline int idx(int gx, int gz) {
    return gz * WORLD_SIZE + gx;
  }

  static inline bool inBounds(int gx, int gz) {
    return gx >= 0 && gx < WORLD_SIZE && gz >= 0 && gz < WORLD_SIZE;
  }

  inline float getHeight(int gx, int gz) const {
    gx = std::clamp(gx, 0, WORLD_SIZE - 1);
    gz = std::clamp(gz, 0, WORLD_SIZE - 1);
    return (float)heightQ[idx(gx, gz)] * 0.01f;
  }

  inline void setHeight(int gx, int gz, float h) {
    if (!inBounds(gx, gz)) return;
    int32_t q = (int32_t)std::round(h * 100.0f);
    q = std::clamp<int32_t>(q, static_cast<int32_t>(-150), static_cast<int32_t>(1400));
    heightQ[idx(gx, gz)] = (int16_t)q;
  }

  float sampleSmoothHeight(float wx, float wz) const {
    // World coord wx, wz in [0, WORLD_SIZE-1]
    float fx = std::clamp(wx, 0.0f, (float)(WORLD_SIZE - 2));
    float fz = std::clamp(wz, 0.0f, (float)(WORLD_SIZE - 2));
    int x0 = (int)fx, z0 = (int)fz;
    float tx = fx - x0, tz = fz - z0;
    float h00 = getHeight(x0, z0);
    float h10 = getHeight(x0 + 1, z0);
    float h01 = getHeight(x0, z0 + 1);
    float h11 = getHeight(x0 + 1, z0 + 1);
    float hx0 = h00 + (h10 - h00) * tx;
    float hx1 = h01 + (h11 - h01) * tx;
    return hx0 + (hx1 - hx0) * tz;
  }

  void generateNaturalWorld(uint32_t newSeed) {
    seed = newSeed;
    cities.clear();
    villagers.clear();

    // Precompute 4 natural lakes & 3 winding river paths
    struct Lake { float cx, cz, rx, rz; };
    const Lake lakes[4] = {
      {138.0f + hash2D(1, 2, seed) * 26.0f, 152.0f + hash2D(3, 4, seed) * 24.0f, 15.0f, 12.0f},
      {242.0f + hash2D(5, 6, seed) * 24.0f, 128.0f + hash2D(7, 8, seed) * 24.0f, 13.0f, 10.0f},
      {122.0f + hash2D(9, 1, seed) * 22.0f, 260.0f + hash2D(2, 9, seed) * 24.0f, 12.0f, 14.0f},
      {268.0f + hash2D(4, 7, seed) * 20.0f, 272.0f + hash2D(8, 3, seed) * 18.0f, 10.0f,  9.0f}, // Desert Oasis!
    };

    for (int gz = 0; gz < WORLD_SIZE; ++gz) {
      for (int gx = 0; gx < WORLD_SIZE; ++gx) {
        int id = idx(gx, gz);
        objKind[id] = OBJ_NONE;
        objRot[id] = 0;
        objColor[id] = 0;

        float nx = (float)gx / (float)WORLD_SIZE; // 0..1
        float nz = (float)gz / (float)WORLD_SIZE; // 0..1

        // Base gentle meadow FBM
        float base = fbm2((float)gx * 0.016f, (float)gz * 0.016f, seed + 11, 4);
        float detail = fbm2((float)gx * 0.055f, (float)gz * 0.055f, seed + 53, 3);

        // Northern mountain range (top 28% of map + northwest peaks)
        float mtnMask = std::max(0.0f, (0.34f - nz) * 2.2f + (0.28f - nx) * 0.7f);
        float ridge = ridged2((float)gx * 0.022f, (float)gz * 0.022f, seed + 101, 4);
        float mountainH = mtnMask > 0.0f ? (ridge * ridge * 6.8f * std::min(1.35f, mtnMask)) : 0.0f;

        // Southern-east golden desert zone
        float desertWarp = (fbm2((float)gx * 0.018f, (float)gz * 0.018f, seed + 211, 3) - 0.5f) * 0.22f;
        float desertMask = (nz * 0.72f + nx * 0.45f) + desertWarp;

        float h = (base - 0.42f) * 1.65f + (detail - 0.5f) * 0.35f + mountainH;
        // Keep central valley (165..225) comfortably buildable
        float distC = std::hypot((float)gx - 192.0f, (float)gz - 192.0f);
        if (distC < 32.0f) {
          float blend = 1.0f - (distC / 32.0f);
          h = h * (1.0f - blend * 0.65f) + 0.35f * blend * 0.65f;
        }

        // Carve 3 meandering rivers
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

        // Carve 4 natural lakes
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

        // Assign biome tile type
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

        // Scatter natural trees, palms, bushes, and boulders (zero buildings!)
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
            // Palms near oasis/rivers, rocks elsewhere in desert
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
        // Pick a new patrol point strictly within 11-tile diameter (radius 5.5) of home
        uint32_t rnd = hashU32((uint32_t)(v.homeGx * 73856093 ^ v.homeGz * 19349663 ^ (int)(v.phase * 100.0f) ^ (int)i * 83492791));
        float ang = ((rnd & 0xFFFFU) / 65535.0f) * 6.2831853f;
        float rad = 1.1f + (((rnd >> 16) & 0xFFFFU) / 65535.0f) * 4.1f; // <= 5.2 tiles (< 5.5)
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
        // Clamp hard inside 5.5-tile radius (11-tile diameter)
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

  // Solid physics collision for King & Royal Warhorse
  bool isBlockedForKing(float wx, float wz, float fromX, float fromZ) const {
    if (wx < 1.5f || wz < 1.5f || wx > (float)(WORLD_SIZE - 2.5f) || wz > (float)(WORLD_SIZE - 2.5f))
      return true;

    int cx = (int)std::round(wx);
    int cz = (int)std::round(wz);
    if (!inBounds(cx, cz)) return true;

    int cid = idx(cx, cz);
    ObjKind centerObj = (ObjKind)objKind[cid];

    // Water check (crossable only if there is a bridge!)
    if (tileType[cid] == TILE_WATER && centerObj != OBJ_BRIDGE) {
      return true;
    }

    // Steep cliff check
    float curH = sampleSmoothHeight(fromX, fromZ);
    float nxtH = sampleSmoothHeight(wx, wz);
    if (std::fabs(nxtH - curH) > 1.05f && centerObj != OBJ_BRIDGE) {
      return true;
    }

    // Check 3x3 neighborhood for solid building/tree/rock colliders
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
          // Gate archway is passable along its open axis!
          uint8_t rot = objRot[idx(gx, gz)] & 1;
          float localForward = (rot == 0) ? std::fabs(oz) : std::fabs(ox);
          float localSide    = (rot == 0) ? std::fabs(ox) : std::fabs(oz);
          // Only block the two side towers, leave center corridor open!
          if (localSide < 0.28f) continue;
          if (localSide < 0.62f && localForward < 0.45f) return true;
          continue;
        }
        if (std::fabs(ox) < r && std::fabs(oz) < r) {
          return true;
        }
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

  void applyToolAt(int gx, int gz, ToolId tool, uint8_t rot, uint8_t colorIdx, bool* outFoundedCity = nullptr) {
    if (!inBounds(gx, gz)) return;
    int id = idx(gx, gz);

    if (tool <= TOOL_WATER) {
      tileType[id] = (TileType)tool;
      if (tool == TOOL_WATER) {
        setHeight(gx, gz, -0.52f);
        if (objKind[id] != OBJ_BRIDGE && objKind[id] != OBJ_NONE) {
          removeVillagersAtHouse(gx, gz);
          objKind[id] = OBJ_NONE;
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

    // Placing object or building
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

    if (ok == OBJ_HOUSE_A || ok == OBJ_HOUSE_B) {
      spawnVillagersForHouse(gx, gz, colorIdx);
    } else if (ok == OBJ_TOWN_CENTER) {
      bool exists = false;
      for (auto& c : cities) {
        if (c.gx == gx && c.gz == gz) { exists = true; break; }
      }
      if (!exists) {
        City c;
        c.gx = gx;
        c.gz = gz;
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

    if (k == OBJ_HOUSE_A || k == OBJ_HOUSE_B) {
      removeVillagersAtHouse(gx, gz);
    } else if (k == OBJ_TOWN_CENTER) {
      cities.erase(
        std::remove_if(cities.begin(), cities.end(),
          [&](const City& c) { return c.gx == gx && c.gz == gz; }),
        cities.end()
      );
    }
    objKind[id] = OBJ_NONE;
    objRot[id] = 0;
    return true;
  }
};
