#include <3ds.h>
#include <sys/stat.h>

#include "math3d.hpp"
#include "ui_font.hpp"
#include "ui_icons.hpp"
#include "renderer3d.hpp"
#include "world.hpp"
#include "models.hpp"
#include "audio_synth.hpp"
#include "crossplay_net.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

constexpr int TOP_W = 400;
constexpr int TOP_H = 240;
constexpr int BOT_W = 320;
constexpr int BOT_H = 240;
constexpr int MINIMAP_SZ = 72;

constexpr const char* SAVE_DIR = "sdmc:/3ds/ReinoDeBolsillo";
constexpr const char* SAVE_FILE = "sdmc:/3ds/ReinoDeBolsillo/reino.bin";
constexpr uint32_t SAVE_MAGIC = 0x52444233U; // "RDB3"
constexpr uint32_t SAVE_VER = 1;

struct SaveHeader3DS {
  uint32_t magic;
  uint32_t version;
  uint32_t seed;
  uint32_t cityCount;
  float kingX;
  float kingZ;
  uint8_t playerColor;
  uint8_t reserved[3];
};

bool saveWorld3DS(const KingdomWorld& w, float kingX, float kingZ, uint8_t pColor) {
  mkdir("sdmc:/3ds", 0777);
  mkdir(SAVE_DIR, 0777);
  FILE* f = std::fopen(SAVE_FILE, "wb");
  if (!f) return false;

  SaveHeader3DS hdr{};
  hdr.magic = SAVE_MAGIC;
  hdr.version = SAVE_VER;
  hdr.seed = w.seed;
  hdr.cityCount = (uint32_t)w.cities.size();
  hdr.kingX = kingX;
  hdr.kingZ = kingZ;
  hdr.playerColor = pColor;
  hdr.reserved[0] = (uint8_t)w.gameMode;
  hdr.reserved[1] = (uint8_t)std::clamp(w.kingHp, 0, 255);
  hdr.reserved[2] = (uint8_t)std::min(255, w.kingKills);

  std::fwrite(&hdr, sizeof(hdr), 1, f);
  std::fwrite(w.tileType, sizeof(w.tileType), 1, f);
  std::fwrite(w.heightQ, sizeof(w.heightQ), 1, f);
  std::fwrite(w.objKind, sizeof(w.objKind), 1, f);
  std::fwrite(w.objRot, sizeof(w.objRot), 1, f);
  std::fwrite(w.objColor, sizeof(w.objColor), 1, f);
  if (!w.cities.empty()) {
    std::fwrite(w.cities.data(), sizeof(City), w.cities.size(), f);
  }
  std::fclose(f);
  return true;
}

bool loadWorld3DS(KingdomWorld& w, float& kingX, float& kingZ, uint8_t& pColor) {
  FILE* f = std::fopen(SAVE_FILE, "rb");
  if (!f) return false;

  SaveHeader3DS hdr{};
  if (std::fread(&hdr, sizeof(hdr), 1, f) != 1 || hdr.magic != SAVE_MAGIC || hdr.version != SAVE_VER) {
    std::fclose(f);
    return false;
  }

  w.seed = hdr.seed;
  kingX = hdr.kingX;
  kingZ = hdr.kingZ;
  pColor = hdr.playerColor % 6;
  w.setGameMode(hdr.reserved[0] == 1 ? MODE_COMBAT : MODE_PEACEFUL);
  if (hdr.reserved[1] > 0) w.kingHp = std::min((int)hdr.reserved[1], w.kingMaxHp);
  w.kingKills = (int)hdr.reserved[2];

  std::fread(w.tileType, sizeof(w.tileType), 1, f);
  std::fread(w.heightQ, sizeof(w.heightQ), 1, f);
  std::fread(w.objKind, sizeof(w.objKind), 1, f);
  std::fread(w.objRot, sizeof(w.objRot), 1, f);
  std::fread(w.objColor, sizeof(w.objColor), 1, f);

  w.cities.clear();
  if (hdr.cityCount > 0 && hdr.cityCount < 1024) {
    w.cities.resize(hdr.cityCount);
    std::fread(w.cities.data(), sizeof(City), hdr.cityCount, f);
  }
  std::fclose(f);

  w.villagers.clear();
  for (int gz = 0; gz < WORLD_SIZE; ++gz) {
    for (int gx = 0; gx < WORLD_SIZE; ++gx) {
      int id = KingdomWorld::idx(gx, gz);
      if (w.objKind[id] == OBJ_HOUSE_A || w.objKind[id] == OBJ_HOUSE_B) {
        w.spawnVillagersForHouse(gx, gz, w.objColor[id]);
      }
    }
  }
  w.rebuildBuildingRegistryFromWorld();
  return true;
}

void rebuildMinimap3DS(const KingdomWorld& w, uint32_t* outPixels) {
  for (int my = 0; my < MINIMAP_SZ; ++my) {
    int gz = (my * WORLD_SIZE) / MINIMAP_SZ;
    for (int mx = 0; mx < MINIMAP_SZ; ++mx) {
      int gx = (mx * WORLD_SIZE) / MINIMAP_SZ;
      TileType tt = (TileType)w.tileType[KingdomWorld::idx(gx, gz)];
      uint32_t col = rgba(76, 136, 52);
      if (tt == TILE_WATER) col = rgba(42, 114, 186);
      else if (tt == TILE_SAND) col = rgba(212, 182, 118);
      else if (tt == TILE_SNOW) col = rgba(232, 240, 248);
      else if (tt == TILE_DIRT) col = rgba(138, 102, 66);
      else if (tt == TILE_COBBLE) col = rgba(146, 148, 154);
      outPixels[my * MINIMAP_SZ + mx] = col;
    }
  }
}

// Blits landscape 0xAABBGGRR buffer to 3DS hardware portrait-rotated 24-bit BGR framebuffer
void blitLandscapeTo3DS(const uint32_t* src, uint8_t* dstBGR, int w, int h) {
  for (int x = 0; x < w; ++x) {
    uint8_t* colOut = dstBGR + x * h * 3;
    for (int y = h - 1; y >= 0; --y) {
      uint32_t c = src[y * w + x];
      *colOut++ = (uint8_t)((c >> 16) & 0xFFU); // B
      *colOut++ = (uint8_t)((c >> 8)  & 0xFFU); // G
      *colOut++ = (uint8_t)(c & 0xFFU);         // R
    }
  }
}

struct Audio3DS {
  static constexpr int SAMPLE_RATE = 22050;
  static constexpr int SAMPLES_PER_BUF = 1024;

  AudioSynthCore synth;
  bool active = false;
  int16_t* pcmBufs[2] = {nullptr, nullptr};
  ndspWaveBuf waveBufs[2]{};

  void init() {
    synth.init(SAMPLE_RATE);
    if (R_FAILED(ndspInit())) {
      active = false;
      return;
    }
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(0);
    ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
    ndspChnSetRate(0, (float)SAMPLE_RATE);
    ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);

    float mix[12] = {1.0f, 1.0f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    ndspChnSetMix(0, mix);

    size_t byteSz = SAMPLES_PER_BUF * 2 * sizeof(int16_t);
    for (int i = 0; i < 2; ++i) {
      pcmBufs[i] = (int16_t*)linearAlloc(byteSz);
      if (pcmBufs[i]) {
        std::memset(&waveBufs[i], 0, sizeof(ndspWaveBuf));
        waveBufs[i].data_vaddr = pcmBufs[i];
        waveBufs[i].nsamples = SAMPLES_PER_BUF;
        waveBufs[i].status = NDSP_WBUF_DONE;
      }
    }
    active = (pcmBufs[0] != nullptr && pcmBufs[1] != nullptr);
  }

  void pump() {
    if (!active) return;
    for (int i = 0; i < 2; ++i) {
      if (waveBufs[i].status == NDSP_WBUF_DONE) {
        synth.renderStereoPCM16(pcmBufs[i], SAMPLES_PER_BUF);
        DSP_FlushDataCache(pcmBufs[i], SAMPLES_PER_BUF * 2 * sizeof(int16_t));
        ndspChnWaveBufAdd(0, &waveBufs[i]);
      }
    }
  }

  void shutdown() {
    if (!active) return;
    ndspExit();
    for (int i = 0; i < 2; ++i) {
      if (pcmBufs[i]) {
        linearFree(pcmBufs[i]);
        pcmBufs[i] = nullptr;
      }
    }
    active = false;
  }
};

} // namespace

int main(int argc, char** argv) {
  (void)argc; (void)argv;
  osSetSpeedupEnable(true); // Unlocks 804MHz clock on New 3DS cleanly
  gfxInitDefault();

  static uint32_t topFB[TOP_W * TOP_H];
  static uint32_t topTurboFB[(TOP_W / 2) * (TOP_H / 2)];
  static uint32_t botFB[BOT_W * BOT_H];
  static uint16_t zBuffer[TOP_W * TOP_H];
  static uint32_t minimapCache[MINIMAP_SZ * MINIMAP_SZ];

  static KingdomWorld world;
  static Renderer3D renderer;
  static Audio3DS audio;
  static CrossplayNetManager net;

  renderer.init(zBuffer);
  world.generateNaturalWorld(4219U);
  rebuildMinimap3DS(world, minimapCache);
  audio.init();

  bool modeSelectOverlay = true;
  bool kingMode = false;
  bool horseMounted = false;
  bool demolishMode = false;
  bool netOverlay = false;
  int netSelOctet = 3;
  int resDiv = 1; // 1 = 400x240 native, 2 = 200x120 turbo
  uint8_t playerColor = 0;
  uint8_t buildRot = 0;
  ToolCategory activeCat = CAT_EDIFICIOS;
  ToolId selectedTool = TOOL_TOWN_CENTER;

  float camX = 192.0f, camZ = 192.0f;
  float camYaw = 0.72f, camPitch = 0.76f, camZoom = 13.0f;
  float kingX = 192.0f, kingZ = 192.0f, kingYaw = 0.0f, kingMovePhase = 0.0f;
  float hoofTimer = 0.0f;
  int lastPaintGx = -1, lastPaintGz = -1;

  char toastMsg[64] = "PULSA A PARA CONSTRUIR O TOCA ABAJO";
  float toastTimer = 3.0f;
  auto showToast = [&](const char* m) {
    std::snprintf(toastMsg, sizeof(toastMsg), "%s", m);
    toastTimer = 2.4f;
  };

  std::vector<ToolId> catTools;
  auto refreshCatTools = [&]() {
    catTools.clear();
    for (int i = 0; i < TOOL_COUNT; ++i) {
      if (kTools[i].cat == activeCat) catTools.push_back(kTools[i].id);
    }
  };
  refreshCatTools();

  auto placeAt = [&](int gx, int gz, bool continuous) {
    if (net.pvpAliveState != 0 || net.pvpMatchEnded) {
      if (!continuous) {
        showToast(net.pvpMatchEnded ? "PARTIDA TERMINADA" :
                  (net.pvpAliveState == 2 ? "ESPECTADOR - BLOQUEADO" : "ESPERANDO REAPARICION"));
      }
      return;
    }
    if (continuous && gx == lastPaintGx && gz == lastPaintGz) return;
    lastPaintGx = gx; lastPaintGz = gz;
    if (demolishMode) {
      if (world.demolishAt(gx, gz)) {
        net.sendDemolish(gx, gz);
        net.hostCheckMatchState(world, playerColor, toastMsg, sizeof(toastMsg));
        audio.synth.triggerSfx(2);
        if (!continuous) showToast("ELEMENTO DEMOLIDO");
      }
      return;
    }
    bool founded = false;
    world.applyToolAt(gx, gz, selectedTool, buildRot, playerColor, &founded, net.localSlot);
    net.sendTool(gx, gz, selectedTool, buildRot, playerColor);
    if (selectedTool <= TOOL_WATER) {
      minimapCache[(gz * MINIMAP_SZ / WORLD_SIZE) * MINIMAP_SZ + (gx * MINIMAP_SZ / WORLD_SIZE)] =
        (selectedTool == TOOL_WATER) ? rgba(42, 114, 186) :
        (selectedTool == TOOL_SAND)  ? rgba(212, 182, 118) :
        (selectedTool == TOOL_SNOW)  ? rgba(232, 240, 248) :
        (selectedTool == TOOL_DIRT)  ? rgba(138, 102, 66) :
        (selectedTool == TOOL_COBBLE)? rgba(146, 148, 154) : rgba(76, 136, 52);
    }
    if (founded) {
      audio.synth.triggerSfx(4);
      char buf[64];
      std::snprintf(buf, sizeof(buf), "CIUDAD: %s", world.cities.back().name);
      showToast(buf);
    } else if (selectedTool == TOOL_WATER) {
      audio.synth.triggerSfx(6);
    } else {
      audio.synth.triggerSfx(1);
    }
  };

  bool touchWasDown = false;
  u64 lastMs = osGetTime();
  float totalTime = 0.0f;
  float fpsAccum = 0.0f;
  int fpsFrames = 0, currentFps = 60;

  while (aptMainLoop()) {
    u64 nowMs = osGetTime();
    float dt = (float)(nowMs - lastMs) * 0.001f;
    lastMs = nowMs;
    if (dt < 0.001f) dt = 0.016f;
    if (dt > 0.06f) dt = 0.06f;
    totalTime += dt;
    if (toastTimer > 0.0f) toastTimer -= dt;

    fpsAccum += dt;
    ++fpsFrames;
    if (fpsAccum >= 0.5f) {
      currentFps = (int)std::round((float)fpsFrames / fpsAccum);
      fpsAccum = 0.0f; fpsFrames = 0;
    }

    audio.pump();
    hidScanInput();
    u32 kDown = hidKeysDown();
    u32 kHeld = hidKeysHeld();

    if (modeSelectOverlay) {
      camYaw += dt * 0.16f;
      if (kDown & KEY_DLEFT) { world.setGameMode(MODE_PEACEFUL); net.aiBotEnabled = false; audio.synth.triggerSfx(3); }
      if (kDown & KEY_DRIGHT) { world.setGameMode(MODE_COMBAT); net.aiBotEnabled = true; net.aiRivalMode = true; audio.synth.triggerSfx(3); }
      if (kDown & KEY_A) {
        if (world.gameMode == MODE_COMBAT) { net.aiBotEnabled = true; net.aiRivalMode = true; }
        modeSelectOverlay = false;
        audio.synth.triggerSfx(4);
        showToast(world.gameMode == MODE_COMBAT ? "MULTI + IA RIVAL: PON CUARTELES" : "MODO PACIFICO SOLO ACTIVO");
      } else if (kDown & KEY_Y) {
        if (loadWorld3DS(world, kingX, kingZ, playerColor)) {
          if (world.gameMode == MODE_COMBAT) world.setGameMode(MODE_PEACEFUL);
          rebuildMinimap3DS(world, minimapCache);
          camX = kingX; camZ = kingZ;
          modeSelectOverlay = false;
          audio.synth.triggerSfx(4);
          showToast("PARTIDA SD CARGADA (SOLO PACIFICO)");
        } else {
          showToast("SIN GUARDADO PREVIO");
        }
      }
      bool tDown = (kHeld & KEY_TOUCH) != 0;
      if (tDown && !touchWasDown) {
        touchPosition tp{};
        hidTouchRead(&tp);
        int tx = tp.px, ty = tp.py;
        if (ty >= 44 && ty <= 148) {
          if (tx >= 10 && tx <= 156) { world.setGameMode(MODE_PEACEFUL); net.aiBotEnabled = false; audio.synth.triggerSfx(3); }
          else if (tx >= 164 && tx <= 310) { world.setGameMode(MODE_COMBAT); net.aiBotEnabled = true; net.aiRivalMode = true; audio.synth.triggerSfx(3); }
        } else if (ty >= 160 && ty <= 202) {
          if (tx >= 10 && tx <= 198) {
            if (world.gameMode == MODE_COMBAT) { net.aiBotEnabled = true; net.aiRivalMode = true; }
            modeSelectOverlay = false;
            audio.synth.triggerSfx(4);
            showToast(world.gameMode == MODE_COMBAT ? "MULTI + IA RIVAL: PON CUARTELES" : "MODO PACIFICO SOLO ACTIVO");
          } else if (tx >= 204 && tx <= 310) {
            if (loadWorld3DS(world, kingX, kingZ, playerColor)) {
              if (world.gameMode == MODE_COMBAT) world.setGameMode(MODE_PEACEFUL);
              rebuildMinimap3DS(world, minimapCache);
              camX = kingX; camZ = kingZ;
              modeSelectOverlay = false;
              audio.synth.triggerSfx(4);
              showToast("PARTIDA SD CARGADA (SOLO PACIFICO)");
            } else {
              showToast("SIN GUARDADO PREVIO");
            }
          }
        }
      }
      touchWasDown = tDown;
    } else {
    if (kDown & KEY_START) {
      // Quick Exit check if holding SELECT+START, otherwise save progress to SDMC
      if (kHeld & KEY_SELECT) break;
      if (saveWorld3DS(world, kingX, kingZ, playerColor)) showToast("GUARDADO EN SD:/3DS/");
      else showToast("NO SE PUDO GUARDAR EN SD");
      audio.synth.triggerSfx(4);
    }

    // Circle Pad movement
    circlePosition cpad{};
    hidCircleRead(&cpad);
    float lx = (std::abs((int)cpad.dx) > 18) ? std::clamp((float)cpad.dx / 154.0f, -1.0f, 1.0f) : 0.0f;
    float ly = (std::abs((int)cpad.dy) > 18) ? std::clamp((float)cpad.dy / 154.0f, -1.0f, 1.0f) : 0.0f;

    // New 3DS C-Stick camera orbit
    circlePosition cstk{};
    hidCstickRead(&cstk);
    float rx = (std::abs((int)cstk.dx) > 20) ? std::clamp((float)cstk.dx / 140.0f, -1.0f, 1.0f) : 0.0f;
    float ry = (std::abs((int)cstk.dy) > 20) ? std::clamp((float)cstk.dy / 140.0f, -1.0f, 1.0f) : 0.0f;
    camYaw -= rx * 2.0f * dt;
    camPitch = std::clamp(camPitch - ry * 1.3f * dt, 0.44f, 1.30f);

    if (kHeld & KEY_L) camYaw += 1.6f * dt;
    if (kHeld & KEY_R) camYaw -= 1.6f * dt;
    if (kHeld & KEY_ZL) camZoom = std::min(22.0f, camZoom + 10.0f * dt);
    if (kHeld & KEY_ZR) camZoom = std::max(6.0f, camZoom - 10.0f * dt);

    if (net.pvpMatchEnded && !netOverlay) {
      if (kDown & KEY_A) {
        net.sendRematch(world, playerColor);
        audio.synth.triggerSfx(4);
        showToast("INICIANDO REVANCHA...");
      } else if (kDown & KEY_B) {
        net.disconnect();
        net.aiBotEnabled = false;
        world.setGameMode(MODE_PEACEFUL);
        audio.synth.triggerSfx(3);
        showToast("SALISTE DE LA SALA");
      }
    }

    if (kDown & KEY_Y) {
      if (net.pvpAliveState != 0 || net.pvpMatchEnded) {
        kingMode = false;
        horseMounted = false;
        showToast(net.pvpMatchEnded ? "PARTIDA TERMINADA" :
                  (net.pvpAliveState == 2 ? "MODO ESPECTADOR" : "ESPERANDO REAPARICION"));
      } else {
        kingMode = !kingMode;
        if (kingMode) {
          kingX = std::clamp(camX, 2.0f, (float)(WORLD_SIZE - 3));
          kingZ = std::clamp(camZ, 2.0f, (float)(WORLD_SIZE - 3));
          showToast("MODO REY ACTIVO");
        } else {
          horseMounted = false;
          showToast("MODO ARQUITECTO");
        }
        audio.synth.triggerSfx(3);
      }
    }

    if (kDown & KEY_SELECT) {
      if (kingMode && net.pvpAliveState == 0 && !net.pvpMatchEnded) {
        horseMounted = !horseMounted;
        audio.synth.triggerSfx(5);
        showToast(horseMounted ? "CABALLO REAL MONTADO" : "A PIE");
      } else {
        playerColor = (uint8_t)((playerColor + 1) % 6);
        audio.synth.triggerSfx(3);
      }
    }

    if (kDown & KEY_B && !kingMode && !net.pvpMatchEnded && net.pvpAliveState == 0) {
      demolishMode = !demolishMode;
      audio.synth.triggerSfx(3);
    }
    if (kDown & KEY_X && netOverlay && net.pvpAliveState == 0 && !net.pvpMatchEnded) {
      GameMode nxt = (world.gameMode == MODE_COMBAT) ? MODE_PEACEFUL : MODE_COMBAT;
      world.setGameMode(nxt);
      net.sendGameMode(nxt);
      audio.synth.triggerSfx(4);
      showToast(nxt == MODE_COMBAT ? "MODO SALA: PELEAS" : "MODO SALA: PACIFICO");
    } else if (kDown & KEY_X && !kingMode && !net.pvpMatchEnded && net.pvpAliveState == 0) {
      buildRot = (uint8_t)((buildRot + 1) & 3);
      audio.synth.triggerSfx(3);
    }

    // D-Pad tool / category browsing
    if (!kingMode) {
      if ((kDown & KEY_DUP) || (kDown & KEY_DDOWN)) {
        int d = (kDown & KEY_DDOWN) ? 1 : -1;
        activeCat = (ToolCategory)(((int)activeCat + d + 4) % 4);
        refreshCatTools();
        selectedTool = catTools[0];
        demolishMode = false;
        audio.synth.triggerSfx(3);
      }
      if ((kDown & KEY_DLEFT) || (kDown & KEY_DRIGHT)) {
        int d = (kDown & KEY_DRIGHT) ? 1 : -1;
        int idx = 0;
        for (size_t i = 0; i < catTools.size(); ++i) {
          if (catTools[i] == selectedTool) { idx = (int)i; break; }
        }
        selectedTool = catTools[(idx + d + (int)catTools.size()) % (int)catTools.size()];
        demolishMode = false;
        audio.synth.triggerSfx(3);
      }
    }

    float fwdX = -std::sin(camYaw), fwdZ = -std::cos(camYaw);
    float rightX = std::cos(camYaw), rightZ = -std::sin(camYaw);

    if (kingMode) {
      float mx = rightX * lx + fwdX * ly;
      float mz = rightZ * lx + fwdZ * ly;
      float mag = std::hypot(mx, mz);
      if (mag > 0.05f) {
        mx /= mag; mz /= mag;
        bool gallop = horseMounted && ((kHeld & KEY_B) != 0);
        float sp = horseMounted ? (gallop ? 10.2f : 6.4f) : 3.6f;
        float sx = mx * sp * dt, sz = mz * sp * dt;
        if (!world.isBlockedForKing(kingX + sx, kingZ, kingX, kingZ)) kingX += sx;
        if (!world.isBlockedForKing(kingX, kingZ + sz, kingX, kingZ)) kingZ += sz;
        kingYaw = std::atan2(mx, mz);
        kingMovePhase += dt * (gallop ? 16.0f : (horseMounted ? 11.0f : 8.5f));
        if (horseMounted) {
          hoofTimer -= dt;
          if (hoofTimer <= 0.0f) { audio.synth.triggerSfx(5); hoofTimer = gallop ? 0.22f : 0.34f; }
        }
      }
      camX = kingX; camZ = kingZ;
    } else {
      float panSp = (7.2f + camZoom * 0.35f) * dt;
      camX += (rightX * lx + fwdX * ly) * panSp;
      camZ += (rightZ * lx + fwdZ * ly) * panSp;
    }
    camX = std::clamp(camX, 2.0f, (float)(WORLD_SIZE - 3));
    camZ = std::clamp(camZ, 2.0f, (float)(WORLD_SIZE - 3));

    if (!net.pvpMatchEnded && net.pvpAliveState == 0) {
      if (!kingMode) {
        int cursorGx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
        int cursorGz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);
        if (kDown & KEY_A) {
          lastPaintGx = -1; lastPaintGz = -1;
          placeAt(cursorGx, cursorGz, false);
        } else if ((kHeld & KEY_A) && (selectedTool <= TOOL_ELEV_DOWN || demolishMode)) {
          placeAt(cursorGx, cursorGz, true);
        }
      } else if (kDown & KEY_A) {
        int res = world.kingSwordStrike(kingX, kingZ, kingYaw, playerColor);
        bool hitKing = false;
        if (net.isRealMultiplayer() && world.gameMode == MODE_COMBAT) {
          for (int p = 0; p < CrossplayNetManager::MAX_PEERS; ++p) {
            if (net.aiBotEnabled && p == CrossplayNetManager::MAX_PEERS - 1) continue;
            const PeerMarker& pk = net.peers[p];
            if (!pk.active || !pk.isKing || pk.aliveState != 0) continue;
            if (std::hypot(pk.x - kingX, pk.z - kingZ) <= 4.2f) {
              char pNotice[64] = "";
              net.sendPvpHit(pk.slot, 25, world, playerColor, kingX, kingZ, kingMode, pNotice, sizeof(pNotice));
              if (pNotice[0] != '\0') showToast(pNotice);
              else showToast("ESPADAZO AL REY RIVAL!");
              hitKing = true;
              break;
            }
          }
        }
        audio.synth.triggerSfx((res > 0 || hitKing) ? 7 : 3);
        if (res >= 10) showToast("ENEMIGO DERROTADO (+10 HP)");
      }
    }

    // Bottom Touch Screen interactions (320x240)
    bool touchDown = (kHeld & KEY_TOUCH) != 0;
    if (touchDown && !touchWasDown) {
      touchPosition tp{};
      hidTouchRead(&tp);
      int tx = tp.px, ty = tp.py;

      if (netOverlay) {
        if (ty >= 6 && ty <= 28 && tx >= 246 && tx <= 314) {
          netOverlay = false;
          audio.synth.triggerSfx(3);
        } else if (ty >= 60 && ty <= 84) {
          if (tx >= 6 && tx <= 34) { net.cycleRoomPreset(-1); audio.synth.triggerSfx(3); }
          else if (tx >= 224 && tx <= 252) { net.cycleRoomPreset(1); audio.synth.triggerSfx(3); }
          else if (tx >= 258 && tx <= 314) {
            net.aiBotEnabled = !net.aiBotEnabled;
            net.aiRivalMode = true;
            net.aiCityGx = -1;
            net.aiCityGz = -1;
            if (!net.aiBotEnabled && net.role == CrossplayNetManager::ROLE_OFFLINE) {
              net.clearPeers();
              if (world.gameMode == MODE_COMBAT) world.setGameMode(MODE_PEACEFUL);
            }
            audio.synth.triggerSfx(4);
            showToast(net.aiBotEnabled ? "IA RIVAL ACTIVA" : "IA RIVAL APAGADA");
          } else {
            for (int c = 0; c < 4; ++c) {
              int cx = 112 + c * 28;
              if (tx >= cx && tx <= cx + 24) { net.adjustRoomSuffixChar(c, 1); audio.synth.triggerSfx(3); }
            }
          }
        } else if (ty >= 94 && ty <= 122) {
          for (int k = 0; k < 4; ++k) {
            int ox = 6 + k * 56;
            if (tx >= ox && tx <= ox + 50) { netSelOctet = k; audio.synth.triggerSfx(3); }
          }
        } else if (ty >= 126 && ty <= 152) {
          if (tx >= 6 && tx <= 58) { net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 246) & 255); audio.synth.triggerSfx(3); }
          else if (tx >= 62 && tx <= 114) { net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 255) & 255); audio.synth.triggerSfx(3); }
          else if (tx >= 118 && tx <= 170) { net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 1) & 255); audio.synth.triggerSfx(3); }
          else if (tx >= 174 && tx <= 226) { net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 10) & 255); audio.synth.triggerSfx(3); }
          else if (tx >= 232 && tx <= 314) {
            net.disconnect();
            net.aiBotEnabled = false;
            if (world.gameMode == MODE_COMBAT) world.setGameMode(MODE_PEACEFUL);
            showToast("DESCONECTADO (PACIFICO EN SOLO)");
          }
        } else if (ty >= 162 && ty <= 192) {
          if (tx >= 6 && tx <= 104) {
            if (net.startHostLan()) { audio.synth.triggerSfx(4); showToast("HOST 3DS ACTIVO (19450)"); }
            else showToast(net.statusMsg);
          } else if (tx >= 110 && tx <= 208) {
            if (net.startJoinTcp()) { audio.synth.triggerSfx(3); netOverlay = false; showToast(net.statusMsg); }
            else showToast(net.statusMsg);
          } else if (tx >= 214 && tx <= 314) {
            if (net.startJoinHttpServer()) { audio.synth.triggerSfx(3); netOverlay = false; showToast(net.statusMsg); }
            else showToast(net.statusMsg);
          }
        }
      } else if (net.pvpMatchEnded) {
        if (ty >= 184 && ty <= 222) {
          if (tx >= 12 && tx <= 154) {
            net.sendRematch(world, playerColor);
            audio.synth.triggerSfx(4);
            showToast("INICIANDO REVANCHA...");
          } else if (tx >= 166 && tx <= 308) {
            net.disconnect();
            net.aiBotEnabled = false;
            world.setGameMode(MODE_PEACEFUL);
            audio.synth.triggerSfx(3);
            showToast("SALISTE DE LA SALA");
          }
        } else if (ty >= 54 && ty <= 78 && tx >= 180 && tx <= 236) {
          net.initSystemNet();
          netOverlay = true;
          audio.synth.triggerSfx(3);
        }
      } else {
        // Live Minimap tap-to-jump (x: 242..314, y: 6..78)
        if (!kingMode && tx >= 242 && tx <= 314 && ty >= 6 && ty <= 78) {
          camX = std::clamp((float)((tx - 242) * WORLD_SIZE) / (float)MINIMAP_SZ, 2.0f, (float)(WORLD_SIZE - 3));
          camZ = std::clamp((float)((ty - 6) * WORLD_SIZE) / (float)MINIMAP_SZ, 2.0f, (float)(WORLD_SIZE - 3));
          audio.synth.triggerSfx(3);
        } else if (ty >= 26 && ty <= 50) {
          if (tx >= 6 && tx <= 60) { // REY
            if (net.pvpAliveState != 0) {
              showToast(net.pvpAliveState == 2 ? "MODO ESPECTADOR" : "ESPERANDO REAPARICION");
            } else {
              kingMode = !kingMode;
              if (kingMode) { kingX = camX; kingZ = camZ; } else horseMounted = false;
              audio.synth.triggerSfx(3);
            }
          } else if (tx >= 64 && tx <= 118) { // CABALLO / DEL
            if (net.pvpAliveState != 0) showToast("ACCION BLOQUEADA");
            else if (kingMode) { horseMounted = !horseMounted; audio.synth.triggerSfx(5); }
            else { demolishMode = !demolishMode; audio.synth.triggerSfx(3); }
          } else if (tx >= 122 && tx <= 176) { // TURBO 3D
            resDiv = (resDiv == 1) ? 2 : 1;
            audio.synth.triggerSfx(3);
          } else if (tx >= 180 && tx <= 236) { // MUS
            audio.synth.musicEnabled.store(!audio.synth.musicEnabled.load());
          }
        } else if (ty >= 54 && ty <= 78) {
          if (tx >= 6 && tx <= 62) { // GUARDAR SD
            if (saveWorld3DS(world, kingX, kingZ, playerColor)) showToast("GUARDADO SD");
            audio.synth.triggerSfx(4);
          } else if (tx >= 66 && tx <= 122) { // CARGAR SD
            if (loadWorld3DS(world, kingX, kingZ, playerColor)) {
              rebuildMinimap3DS(world, minimapCache);
              camX = kingX; camZ = kingZ;
              showToast("CARGADO SD");
              audio.synth.triggerSfx(4);
            } else showToast("SIN GUARDADO");
          } else if (tx >= 126 && tx <= 176) { // COLOR
            playerColor = (uint8_t)((playerColor + 1) % 6);
            audio.synth.triggerSfx(3);
          } else if (tx >= 180 && tx <= 236) { // SALA CROSSPLAY
            net.initSystemNet();
            netOverlay = true;
            audio.synth.triggerSfx(3);
          }
        } else if (net.pvpAliveState == 0 && !kingMode && ty >= 86 && ty <= 112) {
          for (int c = 0; c < 4; ++c) {
            int x0 = 6 + c * 78;
            if (tx >= x0 && tx <= x0 + 74) {
              activeCat = (ToolCategory)c;
              refreshCatTools();
              selectedTool = catTools[0];
              demolishMode = false;
              audio.synth.triggerSfx(3);
              break;
            }
          }
        } else if (net.pvpAliveState == 0 && !kingMode && ty >= 118 && ty <= 212) {
          int col = (tx - 6) / 78;
          int row = (ty - 118) / 48;
          int idx = row * 4 + col;
          if (col >= 0 && col < 4 && row >= 0 && row < 2 && idx < (int)catTools.size()) {
            selectedTool = catTools[idx];
            demolishMode = false;
            audio.synth.triggerSfx(3);
          }
        } else if (net.pvpAliveState == 0 && !kingMode && ty >= 216 && tx >= 204) {
          int cursorGx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
          int cursorGz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);
          placeAt(cursorGx, cursorGz, false);
        } else if (net.pvpAliveState == 0 && kingMode && ty >= 198 && ty <= 228 && tx >= 200 && tx <= 308) {
          int res = world.kingSwordStrike(kingX, kingZ, kingYaw, playerColor);
          bool hitKing = false;
          if (net.isRealMultiplayer() && world.gameMode == MODE_COMBAT) {
            for (int p = 0; p < CrossplayNetManager::MAX_PEERS; ++p) {
              if (net.aiBotEnabled && p == CrossplayNetManager::MAX_PEERS - 1) continue;
              const PeerMarker& pk = net.peers[p];
              if (!pk.active || !pk.isKing || pk.aliveState != 0) continue;
              if (std::hypot(pk.x - kingX, pk.z - kingZ) <= 4.2f) {
                char pNotice[64] = "";
                net.sendPvpHit(pk.slot, 25, world, playerColor, kingX, kingZ, kingMode, pNotice, sizeof(pNotice));
                if (pNotice[0] != '\0') showToast(pNotice);
                else showToast("ESPADAZO AL REY RIVAL!");
                hitKing = true;
                break;
              }
            }
          }
          audio.synth.triggerSfx((res > 0 || hitKing) ? 7 : 3);
          if (res >= 10) showToast("ENEMIGO DERROTADO (+10 HP)");
        }
      }
    }
    touchWasDown = touchDown;
    } // end if (!modeSelectOverlay)

    world.updateVillagers(dt);
    bool multiCombatAllowed = net.connected || net.aiBotEnabled || (net.role != CrossplayNetManager::ROLE_OFFLINE);
    if (!modeSelectOverlay && !multiCombatAllowed && world.gameMode == MODE_COMBAT) {
      world.setGameMode(MODE_PEACEFUL);
    }
    if (!modeSelectOverlay) {
      bool kingHurt = false, kingDefeated = false, towerVolley = false, buildingCollapsed = false;
      world.updateCombat(dt, kingMode ? kingX : camX, kingMode ? kingZ : camZ,
                         kingMode && (net.pvpAliveState == 0) && !net.pvpMatchEnded,
                         playerColor, multiCombatAllowed,
                         kingHurt, kingDefeated, towerVolley, buildingCollapsed);
      if (buildingCollapsed) {
        rebuildMinimap3DS(world, minimapCache);
        net.hostCheckMatchState(world, playerColor, toastMsg, sizeof(toastMsg));
        audio.synth.triggerSfx(2);
        showToast("EDIFICIO DERRUMBADO!");
      }
      if (kingDefeated) {
        if (net.isRealMultiplayer()) {
          kingMode = false;
          horseMounted = false;
          char sdNotice[64] = "";
          net.sendSelfDead(world, playerColor, sdNotice, sizeof(sdNotice));
          audio.synth.triggerSfx(8);
          showToast(sdNotice[0] ? sdNotice : "CAISTE! REAPARECIENDO EN 30S");
        } else {
          kingX = 192.0f; kingZ = 192.0f;
          camX = 192.0f; camZ = 192.0f;
          audio.synth.triggerSfx(8);
          showToast("HERIDO - REGRESAS AL REINO (100 HP)");
        }
      } else if (kingHurt) {
        audio.synth.triggerSfx(8);
      } else if (towerVolley) {
        audio.synth.triggerSfx(7);
      }
    }

    bool netWorldReset = false;
    char netNotice[64] = "";
    if (net.update(dt, world, kingMode ? kingX : camX, kingMode ? kingZ : camZ, playerColor, kingMode,
                   netWorldReset, netNotice, sizeof(netNotice), horseMounted, kingYaw, world.swordSwingTimer > 0.0f)) {
      rebuildMinimap3DS(world, minimapCache);
    }
    if (netNotice[0] != '\0') showToast(netNotice);
    if (net.pvpForceExitKing) {
      net.pvpForceExitKing = false;
      kingMode = false;
      horseMounted = false;
    }
    if (net.pvpAliveState != 0) {
      kingMode = false;
      horseMounted = false;
    }
    if (net.pvpRespawnTeleportPending) {
      net.pvpRespawnTeleportPending = false;
      kingX = net.pvpRespawnX;
      kingZ = net.pvpRespawnZ;
      camX = kingX;
      camZ = kingZ;
      world.kingHp = 100;
      net.pvpHp = 100;
      kingMode = true;
      horseMounted = false;
      audio.synth.triggerSfx(4);
    }
    if (net.isRealMultiplayer() && world.gameMode == MODE_COMBAT && net.pvpAliveState == 0) {
      if (net.pvpHp < world.kingHp) world.kingHp = net.pvpHp;
    }

    // ================== TOP SCREEN 3D RENDER (400x240) ==================
    float targetH = world.sampleSmoothHeight(camX, camZ) + (kingMode ? 0.55f : 0.0f);
    Vec3 targetPos{camX, targetH, camZ};
    float horizDist = camZoom * std::cos(camPitch);
    float vertDist = camZoom * std::sin(camPitch);
    Vec3 eyePos{
      targetPos.x + std::sin(camYaw) * horizDist,
      targetPos.y + vertDist,
      targetPos.z + std::cos(camYaw) * horizDist
    };

    float farFog = 18.0f + camZoom * 1.15f;
    uint32_t* target3D = (resDiv == 2) ? topTurboFB : topFB;
    renderer.beginFrame(target3D, TOP_W, TOP_H, resDiv, eyePos, targetPos, farFog);

    int cursorGx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
    int cursorGz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);
    int visRad = std::clamp((int)(camZoom * 0.90f) + 5, 11, 16);
    int minX = std::max(0, cursorGx - visRad);
    int maxX = std::min(WORLD_SIZE - 2, cursorGx + visRad);
    int minZ = std::max(0, cursorGz - visRad);
    int maxZ = std::min(WORLD_SIZE - 2, cursorGz + visRad);

    auto cornerH = [&](int vx, int vz) -> float {
      return (world.getHeight(vx, vz) + world.getHeight(vx - 1, vz) +
              world.getHeight(vx, vz - 1) + world.getHeight(vx - 1, vz - 1)) * 0.25f;
    };

    for (int gz = minZ; gz <= maxZ; ++gz) {
      for (int gx = minX; gx <= maxX; ++gx) {
        int id = KingdomWorld::idx(gx, gz);
        float tileY = world.getHeight(gx, gz);
        if (!renderer.isPointVisible({(float)gx, tileY, (float)gz}, 2.4f)) continue;
        TileType tt = (TileType)world.tileType[id];
        float x0 = (float)gx - 0.5f, x1 = (float)gx + 0.5f;
        float z0 = (float)gz - 0.5f, z1 = (float)gz + 0.5f;
        float h00, h10, h01, h11;
        if (tt == TILE_WATER) { h00 = h10 = h01 = h11 = WATER_Y; }
        else { h00 = cornerH(gx, gz); h10 = cornerH(gx + 1, gz); h01 = cornerH(gx, gz + 1); h11 = cornerH(gx + 1, gz + 1); }

        ColorRGB tileCol = getTileBaseColor(tt, gx, gz, totalTime);
        uint8_t tint = (!kingMode && gx == cursorGx && gz == cursorGz) ? (demolishMode ? 2 : 1) : 0;
        Vec3 v00{x0, h00, z0}, v10{x1, h10, z0}, v01{x0, h01, z1}, v11{x1, h11, z1};
        renderer.drawTri3D(v00, v01, v11, tileCol, false, tint);
        renderer.drawTri3D(v00, v11, v10, tileCol, false, tint);
      }
    }

    for (int gz = minZ; gz <= maxZ; ++gz) {
      for (int gx = minX; gx <= maxX; ++gx) {
        int id = KingdomWorld::idx(gx, gz);
        ObjKind ok = (ObjKind)world.objKind[id];
        if (ok == OBJ_NONE) continue;
        float gh = world.getHeight(gx, gz);
        if (!renderer.isPointVisible({(float)gx, gh + 0.5f, (float)gz}, 2.2f)) continue;
        uint8_t tint = (!kingMode && demolishMode && gx == cursorGx && gz == cursorGz) ? 2 : 0;
        drawObject3D(renderer, ok, {(float)gx, gh, (float)gz}, world.objRot[id], world.objColor[id], totalTime, tint);
        if (world.objHp[id] < world.objMaxHp[id]) {
          drawBuildingHpBar3D(renderer, (float)gx, gh, (float)gz, world.objHp[id], world.objMaxHp[id], world.objColor[id]);
        }
      }
    }

    for (const auto& v : world.villagers) {
      if (v.x < (float)minX || v.x > (float)maxX || v.z < (float)minZ || v.z > (float)maxZ) continue;
      float gh = world.sampleSmoothHeight(v.x, v.z);
      if (renderer.isPointVisible({v.x, gh + 0.3f, v.z}, 1.2f)) drawVillager3D(renderer, v, gh);
    }

    for (const auto& sd : world.soldiers) {
      if (sd.x < (float)minX - 2.0f || sd.x > (float)maxX + 2.0f ||
          sd.z < (float)minZ - 2.0f || sd.z > (float)maxZ + 2.0f) continue;
      float gh = world.sampleSmoothHeight(sd.x, sd.z);
      if (renderer.isPointVisible({sd.x, gh + 0.5f, sd.z}, 1.5f)) drawSoldier3D(renderer, sd, gh, playerColor);
    }

    if (kingMode) {
      float kh = world.sampleSmoothHeight(kingX, kingZ);
      drawKingAndHorse3D(renderer, kingX, kh, kingZ, kingYaw, horseMounted, kingMovePhase, playerColor);
      drawKingSwordSlash3D(renderer, kingX, kh, kingZ, kingYaw, world.swordSwingTimer);
    } else {
      float c00 = cornerH(cursorGx, cursorGz), c10 = cornerH(cursorGx + 1, cursorGz);
      float c01 = cornerH(cursorGx, cursorGz + 1), c11 = cornerH(cursorGx + 1, cursorGz + 1);
      if ((TileType)world.tileType[KingdomWorld::idx(cursorGx, cursorGz)] == TILE_WATER) {
        c00 = c10 = c01 = c11 = WATER_Y;
      }
      renderer.drawGroundCursor((float)cursorGx, (float)cursorGz, c00, c10, c01, c11,
                                (float)(buildRot & 3) * 1.5707963f, demolishMode);
      if (!demolishMode && kTools[selectedTool].obj != OBJ_NONE) {
        drawObject3D(renderer, kTools[selectedTool].obj,
                     {(float)cursorGx, world.getHeight(cursorGx, cursorGz) + 0.05f, (float)cursorGz},
                     buildRot, playerColor, totalTime, 1);
      }
    }

    for (int p = 0; p < CrossplayNetManager::MAX_PEERS; ++p) {
      if (!net.peers[p].active) continue;
      float py = world.sampleSmoothHeight(net.peers[p].x, net.peers[p].z);
      if (renderer.isPointVisible({net.peers[p].x, py + 0.8f, net.peers[p].z}, 2.0f)) {
        drawTeammateMarker3D(renderer, net.peers[p], py, totalTime);
      }
    }

    renderer.composeToSysFB(topFB);

    // Top Screen crisp status strip
    UIViewport topVP{topFB, TOP_W, TOP_H};
    const uint32_t colPanel = rgba(24, 18, 13);
    const uint32_t colPanelHi = rgba(44, 33, 22);
    const uint32_t colGold = rgba(232, 188, 76);
    const uint32_t colGoldHi = rgba(255, 226, 128);
    const uint32_t colGoldDim = rgba(124, 92, 38);
    const uint32_t colCream = rgba(246, 234, 204);
    const uint32_t colCrimson = rgba(188, 46, 38);

    int shownHp = net.isRealMultiplayer() ? std::min(world.kingHp, net.pvpHp) : world.kingHp;
    drawMedievalPanelVP(topVP, 4, 4, TOP_W - 8, 22, colPanel, colGold, colGoldDim, 225);
    char hdr[76];
    if (modeSelectOverlay) {
      std::snprintf(hdr, sizeof(hdr), "REINO DE BOLSILLO 3DS  |  ELIGE MODO EN LA PANTALLA TACTIL");
    } else if (world.gameMode == MODE_COMBAT) {
      std::snprintf(hdr, sizeof(hdr), "3DS HP:%d K:%d  C:%d  %dFPS  %s  R:%d",
                    shownHp, world.kingKills, (int)world.cities.size(), currentFps,
                    kingMode ? "REY" : (demolishMode ? "DEL" : "OBRA"),
                    net.connected ? (net.activePeerCount() + 1) : 1);
    } else {
      std::snprintf(hdr, sizeof(hdr), "REINO 3DS  C:%d  A:%d  %dFPS  PAZ  R:%d",
                    (int)world.cities.size(), (int)world.villagers.size(), currentFps,
                    net.connected ? (net.activePeerCount() + 1) : 1);
    }
    drawTextVP(topVP, 10, 11, hdr, world.gameMode == MODE_COMBAT ? rgba(255, 206, 192) : colCream, 1);

    if (!modeSelectOverlay && !net.pvpMatchEnded && net.isRealMultiplayer() && world.gameMode == MODE_COMBAT) {
      if (net.pvpAliveState == 1) {
        int sec = std::max(1, (int)std::ceil(net.pvpRespawnSec));
        int tcs = world.countTownCentersFor(net.localSlot, playerColor, true);
        drawMedievalPanelVP(topVP, 40, 30, TOP_W - 80, 30, rgba(96, 24, 24), colGoldHi, colCrimson, 238);
        char rb[56];
        std::snprintf(rb, sizeof(rb), "HAS CAIDO - REAPARECIENDO EN %dS (CU:%d)", sec, tcs);
        drawTextCenteredVP(topVP, TOP_W / 2, 41, rb, colGoldHi, 1);
      } else if (net.pvpAliveState == 2) {
        drawMedievalPanelVP(topVP, 34, 30, TOP_W - 68, 26, rgba(38, 22, 52), colGold, colGoldDim, 238);
        drawTextCenteredVP(topVP, TOP_W / 2, 39, "MODO ESPECTADOR - SIN CENTROS URBANOS", colGoldHi, 1);
      }
    }

    if (!modeSelectOverlay && net.pvpMatchEnded) {
      drawMedievalPanelVP(topVP, 46, 56, 308, 120, colPanel,
                          net.pvpYouWon ? colGoldHi : colCrimson, colGoldDim, 248);
      drawTextCenteredVP(topVP, TOP_W / 2, 74,
                         net.pvpYouWon ? "!HAS GANADO!" : "HAS PERDIDO",
                         net.pvpYouWon ? colGoldHi : rgba(255, 162, 150), 2);
      char wStr[56];
      std::snprintf(wStr, sizeof(wStr), "GANADOR: %s (%dP)",
                    net.pvpWinnerName[0] ? net.pvpWinnerName : "REY", net.pvpTotalPlayers);
      drawTextCenteredVP(topVP, TOP_W / 2, 114, wStr, colCream, 1);
      drawTextCenteredVP(topVP, TOP_W / 2, 146, "(A) REVANCHA   |   (B) SALIR DE SALA", colGold, 1);
    }

    if (toastTimer > 0.0f && toastMsg[0] != '\0') {
      int tw = measureTextWidth(toastMsg, 1) + 18;
      int ty = (!modeSelectOverlay && (net.pvpAliveState != 0 || net.pvpMatchEnded)) ? 196 : 30;
      drawMedievalPanelVP(topVP, (TOP_W - tw) / 2, ty, tw, 18, colPanel, colGoldHi, colGold, 238);
      drawTextCenteredVP(topVP, TOP_W / 2, ty + 5, toastMsg, colGoldHi, 1);
    }

    // ================== BOTTOM TOUCH SCREEN HUD (320x240) ==================
    UIViewport botVP{botFB, BOT_W, BOT_H};
    drawRectVP(botVP, 0, 0, BOT_W, BOT_H, rgba(20, 14, 10));
    drawMedievalPanelVP(botVP, 2, 2, BOT_W - 4, BOT_H - 4, colPanel, colGold, colGoldDim, 255);

    if (modeSelectOverlay) {
      drawTextCenteredVP(botVP, BOT_W / 2, 12, "ELIGE EL MODO ANTES DE EMPEZAR", colGoldHi, 1);
      drawTextCenteredVP(botVP, BOT_W / 2, 26, "(DPAD IZQ / DER O TOCA ABAJO)", rgba(212, 196, 160), 1);

      bool isCombat = (world.gameMode == MODE_COMBAT);
      drawBoxBorderVP(botVP, 10, 44, 146, 104,
                      !isCombat ? rgba(38, 86, 44) : colPanelHi,
                      !isCombat ? colGoldHi : colGoldDim, 250);
      drawTextCenteredVP(botVP, 83, 62, "SOLO (PACIFICO)", !isCombat ? colGoldHi : colCream, 1);
      drawTextCenteredVP(botVP, 83, 86, "CREAR CIUDADES", colCream, 1);
      drawTextCenteredVP(botVP, 83, 102, "SIN COMBATE SOLO", colCream, 1);
      drawTextCenteredVP(botVP, 83, 122, !isCombat ? "[SELECCIONADO]" : "TOCA AQUI", rgba(176, 234, 176), 1);

      drawBoxBorderVP(botVP, 164, 44, 146, 104,
                      isCombat ? rgba(114, 34, 30) : colPanelHi,
                      isCombat ? colGoldHi : colGoldDim, 250);
      drawTextCenteredVP(botVP, 237, 62, "PELEAS (MULTI+IA)", isCombat ? colGoldHi : colCream, 1);
      drawTextCenteredVP(botVP, 237, 86, "CUARTELES", colCream, 1);
      drawTextCenteredVP(botVP, 237, 102, "Y CIUDAD IA RIVAL", colCream, 1);
      drawTextCenteredVP(botVP, 237, 122, isCombat ? "[SELECCIONADO]" : "TOCA AQUI", rgba(255, 192, 184), 1);

      drawBoxBorderVP(botVP, 10, 160, 188, 42, rgba(102, 46, 24), colGoldHi, 252);
      drawTextCenteredVP(botVP, 104, 177, "EMPEZAR MUNDO (A)", colGoldHi, 1);

      drawBoxBorderVP(botVP, 204, 160, 106, 42, colPanelHi, colGold, 250);
      drawTextCenteredVP(botVP, 257, 177, "CARGAR SD (Y)", colCream, 1);

      drawTextCenteredVP(botVP, BOT_W / 2, 214, "CROSSPLAY WEB/VITA/3DS/WIIU LISTO", colGold, 1);
    } else if (netOverlay) {
      drawTextVP(botVP, 8, 10, "CROSSPLAY WEB/VITA/3DS/WIIU", colGoldHi, 1);
      drawBoxBorderVP(botVP, 246, 6, 68, 22, rgba(120, 42, 32), colGoldHi, 250);
      drawTextCenteredVP(botVP, 280, 13, "CERRAR", colCream, 1);

      char ipLine[56];
      std::snprintf(ipLine, sizeof(ipLine), "IP 3DS:%s  %s", net.localIp, net.statusMsg);
      drawTextVP(botVP, 8, 32, ipLine, net.connected ? rgba(112, 224, 128) : colCream, 1);
      drawTextVP(botVP, 8, 46, "CODIGO DE SALA (TOCA LETRAS):", colGold, 1);

      // Room code controls (y: 60..84)
      drawBoxBorderVP(botVP, 6, 60, 28, 24, colPanelHi, colGold, 250);
      drawTextCenteredVP(botVP, 20, 68, "<", colCream, 1);
      drawBoxBorderVP(botVP, 38, 60, 70, 24, rgba(44, 32, 20), colGoldDim, 250);
      char pfx[8];
      std::snprintf(pfx, sizeof(pfx), "%.5s", net.roomCode);
      drawTextCenteredVP(botVP, 73, 68, pfx, colGoldHi, 1);
      for (int c = 0; c < 4; ++c) {
        int cx = 112 + c * 28;
        drawBoxBorderVP(botVP, cx, 60, 24, 24, rgba(96, 58, 22), colGoldHi, 250);
        char chS[2] = {net.roomCode[5 + c] ? net.roomCode[5 + c] : '0', '\0'};
        drawTextCenteredVP(botVP, cx + 12, 68, chS, colGoldHi, 1);
      }
      drawBoxBorderVP(botVP, 224, 60, 28, 24, colPanelHi, colGold, 250);
      drawTextCenteredVP(botVP, 238, 68, ">", colCream, 1);
      drawBoxBorderVP(botVP, 258, 60, 56, 24, net.aiBotEnabled ? rgba(92, 62, 22) : colPanelHi, colGold, 250);
      drawTextCenteredVP(botVP, 286, 68, "BOT IA", net.aiBotEnabled ? colGoldHi : colCream, 1);

      // IPv4 octets (y: 94..122)
      for (int k = 0; k < 4; ++k) {
        int ox = 6 + k * 56;
        bool sel = (netSelOctet == k);
        drawBoxBorderVP(botVP, ox, 94, 50, 28, sel ? rgba(110, 68, 24) : colPanelHi,
                        sel ? colGoldHi : colGoldDim, 250);
        char ob[8];
        std::snprintf(ob, sizeof(ob), "%03u", (unsigned)net.targetIp[k]);
        drawTextCenteredVP(botVP, ox + 25, 104, ob, sel ? colGoldHi : colCream, 1);
      }
      drawTextVP(botVP, 234, 104, "IP PC/HOST", rgba(212, 196, 160), 1);

      // -10 / -1 / +1 / +10 / SALIR (y: 126..152)
      drawBoxBorderVP(botVP, 6, 126, 52, 26, colPanelHi, colGold, 248);
      drawTextCenteredVP(botVP, 32, 135, "-10", colCream, 1);
      drawBoxBorderVP(botVP, 62, 126, 52, 26, colPanelHi, colGold, 248);
      drawTextCenteredVP(botVP, 88, 135, "-1", colCream, 1);
      drawBoxBorderVP(botVP, 118, 126, 52, 26, colPanelHi, colGold, 248);
      drawTextCenteredVP(botVP, 144, 135, "+1", colCream, 1);
      drawBoxBorderVP(botVP, 174, 126, 52, 26, colPanelHi, colGold, 248);
      drawTextCenteredVP(botVP, 200, 135, "+10", colCream, 1);
      drawBoxBorderVP(botVP, 232, 126, 82, 26, colPanelHi, colCrimson, 248);
      drawTextCenteredVP(botVP, 273, 135, "DESCON.", rgba(255, 166, 156), 1);

      // Connect actions (y: 162..192)
      drawBoxBorderVP(botVP, 6, 162, 98, 30, rgba(42, 92, 46), colGoldHi, 252);
      drawTextCenteredVP(botVP, 55, 173, "HOST 19450", colCream, 1);
      drawBoxBorderVP(botVP, 110, 162, 98, 30, rgba(36, 72, 118), colGoldHi, 252);
      drawTextCenteredVP(botVP, 159, 173, "TCP 19450", colCream, 1);
      drawBoxBorderVP(botVP, 214, 162, 100, 30, rgba(96, 56, 28), colGoldHi, 252);
      drawTextCenteredVP(botVP, 264, 173, "WEB :3000", colGoldHi, 1);

      // Peers strip
      char peersStr[64];
      int cnt = net.activePeerCount();
      if (cnt == 0) {
        std::snprintf(peersStr, sizeof(peersStr), "SOLO TU (3DS) | [X] MODO:%s",
                      world.gameMode == MODE_COMBAT ? "PELEAS" : "PAZ");
      } else {
        int off = std::snprintf(peersStr, sizeof(peersStr), "(%s) ALIADOS:%d",
                                world.gameMode == MODE_COMBAT ? "PELEAS" : "PAZ", cnt);
        for (int p = 0; p < CrossplayNetManager::MAX_PEERS && off < 50; ++p) {
          if (net.peers[p].active) {
            off += std::snprintf(peersStr + off, sizeof(peersStr) - off, " [%s]",
                                 CrossplayNetManager::platformTag(net.peers[p].platform));
          }
        }
      }
      drawTextVP(botVP, 8, 208, peersStr, colCream, 1);
    } else {
      drawTextVP(botVP, 8, 9, "REINO DE BOLSILLO", colGoldHi, 1);
      ColorRGB bc = getPlayerBannerColor(playerColor);
      drawRectVP(botVP, 124, 8, 12, 10, rgba(bc.r, bc.g, bc.b));

      // Action row 1 (y: 26..50)
      drawBoxBorderVP(botVP, 6, 26, 54, 24, kingMode ? rgba(118, 48, 24) : colPanelHi, colGold, 250);
      drawTextCenteredVP(botVP, 33, 34, "REY", kingMode ? colGoldHi : colCream, 1);

      if (kingMode) {
        drawBoxBorderVP(botVP, 64, 26, 54, 24, horseMounted ? rgba(102, 66, 28) : colPanelHi, colGold, 250);
        drawTextCenteredVP(botVP, 91, 34, horseMounted ? "JINET" : "A PIE", colCream, 1);
      } else {
        drawBoxBorderVP(botVP, 64, 26, 54, 24, demolishMode ? colCrimson : colPanelHi, colGold, 250);
        drawTextCenteredVP(botVP, 91, 34, "DEL", demolishMode ? colCream : rgba(244, 178, 164), 1);
      }

      drawBoxBorderVP(botVP, 122, 26, 54, 24, resDiv == 2 ? rgba(52, 92, 42) : colPanelHi, colGold, 250);
      drawTextCenteredVP(botVP, 149, 34, resDiv == 2 ? "FAST" : "HD", colGoldHi, 1);

      drawBoxBorderVP(botVP, 180, 26, 56, 24, colPanelHi, colGold, 250);
      drawTextCenteredVP(botVP, 208, 34, audio.synth.musicEnabled.load() ? "MUS:1" : "MUS:0", colCream, 1);

      // Action row 2 (y: 54..78)
      drawBoxBorderVP(botVP, 6, 54, 56, 24, rgba(46, 98, 46), colGold, 250);
      drawTextCenteredVP(botVP, 34, 62, "GUARD", colCream, 1);

      drawBoxBorderVP(botVP, 66, 54, 56, 24, colPanelHi, colGold, 250);
      drawTextCenteredVP(botVP, 94, 62, "CARGAR", colCream, 1);

      drawBoxBorderVP(botVP, 126, 54, 50, 24, colPanelHi, colGold, 250);
      drawTextCenteredVP(botVP, 151, 62, "COLOR", colGoldHi, 1);

      bool netAct = net.connected || net.aiBotEnabled || (net.role != CrossplayNetManager::ROLE_OFFLINE);
      drawBoxBorderVP(botVP, 180, 54, 56, 24, netAct ? rgba(44, 102, 48) : colPanelHi,
                      netAct ? colGoldHi : colGold, 250);
      drawTextCenteredVP(botVP, 208, 62, net.connected ? "ONL." : "SALA", colGoldHi, 1);

      // Live 72x72 Minimap (x: 242, y: 6)
      drawBoxBorderVP(botVP, 240, 4, MINIMAP_SZ + 4, MINIMAP_SZ + 4, colPanel, colGold, 255);
      for (int y = 0; y < MINIMAP_SZ; ++y) {
        std::memcpy(botFB + (6 + y) * BOT_W + 242, minimapCache + y * MINIMAP_SZ, MINIMAP_SZ * sizeof(uint32_t));
      }
      for (const auto& c : world.cities) {
        int cx = 242 + (c.gx * MINIMAP_SZ) / WORLD_SIZE;
        int cz = 6 + (c.gz * MINIMAP_SZ) / WORLD_SIZE;
        drawRectVP(botVP, cx - 1, cz - 1, 3, 3, colGoldHi);
      }
      for (int p = 0; p < CrossplayNetManager::MAX_PEERS; ++p) {
        if (!net.peers[p].active) continue;
        ColorRGB pc = getPlayerBannerColor(net.peers[p].colorIdx);
        drawRectVP(botVP, 242 + ((int)net.peers[p].x * MINIMAP_SZ) / WORLD_SIZE - 1,
                   6 + ((int)net.peers[p].z * MINIMAP_SZ) / WORLD_SIZE - 1, 3, 3, rgba(pc.r, pc.g, pc.b));
      }
      drawRectVP(botVP, 242 + (cursorGx * MINIMAP_SZ) / WORLD_SIZE - 1,
                 6 + (cursorGz * MINIMAP_SZ) / WORLD_SIZE - 1, 3, 3, rgba(255, 255, 255));

      if (net.pvpMatchEnded) {
        drawMedievalPanelVP(botVP, 8, 86, BOT_W - 16, 144, colPanelHi,
                            net.pvpYouWon ? colGoldHi : colCrimson, colGoldDim, 250);
        drawTextCenteredVP(botVP, BOT_W / 2, 102,
                           net.pvpYouWon ? "!HAS GANADO!" : "HAS PERDIDO",
                           net.pvpYouWon ? colGoldHi : rgba(255, 162, 150), 2);
        char wb[56];
        std::snprintf(wb, sizeof(wb), "GANADOR: %s", net.pvpWinnerName[0] ? net.pvpWinnerName : "REY");
        drawTextCenteredVP(botVP, BOT_W / 2, 140, wb, colCream, 1);
        drawTextCenteredVP(botVP, BOT_W / 2, 158, "ELIGE UNA OPCION:", rgba(212, 196, 160), 1);

        drawBoxBorderVP(botVP, 12, 184, 142, 36, rgba(42, 92, 46), colGoldHi, 252);
        drawTextCenteredVP(botVP, 83, 198, "REVANCHA (A)", colCream, 1);

        drawBoxBorderVP(botVP, 166, 184, 142, 36, rgba(110, 34, 30), colGoldHi, 252);
        drawTextCenteredVP(botVP, 237, 198, "SALIR SALA (B)", colCream, 1);
      } else if (net.pvpAliveState == 1 && net.isRealMultiplayer()) {
        int sec = std::max(1, (int)std::ceil(net.pvpRespawnSec));
        int tcs = world.countTownCentersFor(net.localSlot, playerColor, true);
        drawMedievalPanelVP(botVP, 8, 88, BOT_W - 16, 138, rgba(84, 24, 24), colGoldHi, colCrimson, 250);
        drawTextCenteredVP(botVP, BOT_W / 2, 112, "REY DERROTADO", colGoldHi, 2);
        char rb[56];
        std::snprintf(rb, sizeof(rb), "REAPARECIENDO EN %d S", sec);
        drawTextCenteredVP(botVP, BOT_W / 2, 148, rb, colCream, 1);
        char cb[56];
        std::snprintf(cb, sizeof(cb), "CENTROS URBANOS: %d", tcs);
        drawTextCenteredVP(botVP, BOT_W / 2, 172, cb, rgba(255, 206, 192), 1);
      } else if (net.pvpAliveState == 2) {
        drawMedievalPanelVP(botVP, 8, 88, BOT_W - 16, 138, rgba(36, 22, 52), colGold, colGoldDim, 250);
        drawTextCenteredVP(botVP, BOT_W / 2, 112, "MODO ESPECTADOR", colGoldHi, 2);
        drawTextCenteredVP(botVP, BOT_W / 2, 150, "SIN CENTROS URBANOS", colCream, 1);
        drawTextCenteredVP(botVP, BOT_W / 2, 174, "CAMARA LIBRE ACTIVA", rgba(212, 196, 160), 1);
      } else if (!kingMode) {
        static const char* kCat[4] = {"TERR", "EDIF", "DEFE", "NATU"};
        for (int c = 0; c < 4; ++c) {
          int x0 = 6 + c * 78;
          bool act = (activeCat == (ToolCategory)c);
          drawBoxBorderVP(botVP, x0, 86, 74, 24, act ? rgba(118, 72, 26) : colPanelHi, act ? colGoldHi : colGoldDim, 250);
          drawTextCenteredVP(botVP, x0 + 37, 94, kCat[c], act ? colGoldHi : colCream, 1);
        }

        for (size_t i = 0; i < catTools.size() && i < 8; ++i) {
          ToolId tid = catTools[i];
          int col = (int)i & 3;
          int row = (int)i >> 2;
          int sx = 6 + col * 78;
          int sy = 116 + row * 48;
          bool sel = (!demolishMode && selectedTool == tid);
          drawBoxBorderVP(botVP, sx, sy, 74, 44, sel ? rgba(122, 76, 28) : colPanelHi, sel ? colGoldHi : colGoldDim, 250);
          drawToolIconVP(botVP, sx + 24, sy + 4, tid, playerColor);
          drawTextCenteredVP(botVP, sx + 37, sy + 33, kTools[tid].shortCode, sel ? colGoldHi : colCream, 1);
        }

        drawBoxBorderVP(botVP, 6, 215, 194, 20, colPanelHi, colGoldDim, 250);
        drawTextVP(botVP, 12, 221, demolishMode ? "MODO DEMOLER (B)" : kTools[selectedTool].name, colGoldHi, 1);

        drawBoxBorderVP(botVP, 204, 215, 110, 20, rgba(46, 98, 46), colGoldHi, 255);
        drawTextCenteredVP(botVP, 259, 221, "PONER (A)", colCream, 1);
      } else {
        drawMedievalPanelVP(botVP, 10, 92, BOT_W - 20, 138, colPanelHi, colGold, colGoldDim, 250);
        drawTextCenteredVP(botVP, BOT_W / 2, 104, "MODO REY ACTIVO", colGoldHi, 2);
        if (world.gameMode == MODE_COMBAT) {
          char cb[48];
          std::snprintf(cb, sizeof(cb), "VIDA:%d/100   BAJAS:%d", shownHp, world.kingKills);
          drawTextCenteredVP(botVP, BOT_W / 2, 130, cb, rgba(255, 198, 186), 1);
        }
        drawTextVP(botVP, 18, 150, "CIRCLE PAD: MOVER", colCream, 1);
        drawTextVP(botVP, 18, 166, "SELECT: CABALLO REAL", colCream, 1);
        drawTextVP(botVP, 18, 182, "MANTEN B: GALOPAR", colCream, 1);
        drawTextVP(botVP, 18, 198, "A: ESPADA | Y: OBRA", colGold, 1);

        drawBoxBorderVP(botVP, 200, 198, 108, 26, rgba(132, 36, 32), colGoldHi, 252);
        drawTextCenteredVP(botVP, 254, 207, "ESPADA (A)", colGoldHi, 1);
      }
    }

    // Transfer software buffers to 3DS hardware framebuffers
    u16 fbW = 0, fbH = 0;
    uint8_t* hwTop = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, &fbW, &fbH);
    uint8_t* hwBot = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, &fbW, &fbH);
    if (hwTop) blitLandscapeTo3DS(topFB, hwTop, TOP_W, TOP_H);
    if (hwBot) blitLandscapeTo3DS(botFB, hwBot, BOT_W, BOT_H);

    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();
  }

  net.shutdown();
  audio.shutdown();
  gfxExit();
  return 0;
}
