#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/power.h>
#include <psp2/touch.h>

#include "math3d.hpp"
#include "ui_font.hpp"
#include "ui_icons.hpp"
#include "renderer3d.hpp"
#include "world.hpp"
#include "models.hpp"
#include "audio_vita.hpp"
#include "net_vita.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

constexpr int DISPLAY_STRIDE = 960;
constexpr int FB_PIXELS = DISPLAY_STRIDE * SCREEN_H;
constexpr size_t FB_BYTES_SINGLE = (size_t)FB_PIXELS * sizeof(uint32_t);
constexpr size_t ALIGN_256K(size_t n) { return (n + 0x3FFFFU) & ~0x3FFFFU; }
constexpr size_t FB_SLOT_BYTES = ALIGN_256K(FB_BYTES_SINGLE);

constexpr const char* SAVE_DIR = "ux0:data/ReinoDeBolsillo";
constexpr const char* SAVE_FILE = "ux0:data/ReinoDeBolsillo/reino.bin";
constexpr uint32_t SAVE_MAGIC = 0x52444256U;
constexpr uint32_t SAVE_VER = 1;

constexpr int MINIMAP_SZ = 76;

enum ScreenState : uint8_t {
  STATE_TITLE = 0,
  STATE_PLAYING,
  STATE_MENU,
  STATE_MULTIPLAYER
};

struct SaveHeader {
  uint32_t magic;
  uint32_t version;
  uint32_t seed;
  uint32_t cityCount;
  float kingX;
  float kingZ;
  uint8_t playerColor;
  uint8_t reserved[3];
};

bool saveFileExists() {
  SceIoStat st{};
  return sceIoGetstat(SAVE_FILE, &st) >= 0;
}

bool saveWorldToVita(const KingdomWorld& w, float kingX, float kingZ, uint8_t pColor) {
  sceIoMkdir("ux0:data", 0777);
  sceIoMkdir(SAVE_DIR, 0777);
  SceUID fd = sceIoOpen(SAVE_FILE, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  if (fd < 0) return false;

  SaveHeader hdr{};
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

  sceIoWrite(fd, &hdr, sizeof(hdr));
  sceIoWrite(fd, w.tileType, sizeof(w.tileType));
  sceIoWrite(fd, w.heightQ, sizeof(w.heightQ));
  sceIoWrite(fd, w.objKind, sizeof(w.objKind));
  sceIoWrite(fd, w.objRot, sizeof(w.objRot));
  sceIoWrite(fd, w.objColor, sizeof(w.objColor));
  if (!w.cities.empty()) {
    sceIoWrite(fd, w.cities.data(), (SceSize)(w.cities.size() * sizeof(City)));
  }
  sceIoClose(fd);
  return true;
}

bool loadWorldFromVita(KingdomWorld& w, float& kingX, float& kingZ, uint8_t& pColor) {
  SceUID fd = sceIoOpen(SAVE_FILE, SCE_O_RDONLY, 0);
  if (fd < 0) return false;

  SaveHeader hdr{};
  if (sceIoRead(fd, &hdr, sizeof(hdr)) != (int)sizeof(hdr) ||
      hdr.magic != SAVE_MAGIC || hdr.version != SAVE_VER) {
    sceIoClose(fd);
    return false;
  }

  w.seed = hdr.seed;
  kingX = hdr.kingX;
  kingZ = hdr.kingZ;
  pColor = hdr.playerColor % 6;
  w.setGameMode(hdr.reserved[0] == 1 ? MODE_COMBAT : MODE_PEACEFUL);
  if (hdr.reserved[1] > 0) w.kingHp = std::min((int)hdr.reserved[1], w.kingMaxHp);
  w.kingKills = (int)hdr.reserved[2];

  sceIoRead(fd, w.tileType, sizeof(w.tileType));
  sceIoRead(fd, w.heightQ, sizeof(w.heightQ));
  sceIoRead(fd, w.objKind, sizeof(w.objKind));
  sceIoRead(fd, w.objRot, sizeof(w.objRot));
  sceIoRead(fd, w.objColor, sizeof(w.objColor));

  w.cities.clear();
  if (hdr.cityCount > 0 && hdr.cityCount < 1024) {
    w.cities.resize(hdr.cityCount);
    sceIoRead(fd, w.cities.data(), (SceSize)(hdr.cityCount * sizeof(City)));
  }
  sceIoClose(fd);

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

inline float applyStickCurve(uint8_t raw) {
  float v = ((float)raw - 128.0f) / 127.0f;
  if (std::fabs(v) < 0.15f) return 0.0f;
  // Quadratic curve gives fine tile control near center & fast scroll at edges
  float mag = (std::fabs(v) - 0.15f) / 0.85f;
  mag = std::clamp(mag, 0.0f, 1.0f);
  return (v >= 0.0f ? 1.0f : -1.0f) * (mag * 0.45f + mag * mag * 0.55f);
}

// Accurate 3D terrain raymarching for Front Touchscreen pointing on hills & valleys
bool raymarchTerrain(const KingdomWorld& w, const Vec3& org, const Vec3& dir, int& outGx, int& outGz) {
  if (dir.y > -0.02f) return false;
  float prevT = 0.5f;
  for (float t = 1.0f; t < 68.0f; t += 0.45f) {
    float wx = org.x + dir.x * t;
    float wy = org.y + dir.y * t;
    float wz = org.z + dir.z * t;
    if (wx < 0.0f || wx >= (float)(WORLD_SIZE - 1) || wz < 0.0f || wz >= (float)(WORLD_SIZE - 1)) {
      prevT = t;
      continue;
    }
    float gh = w.sampleSmoothHeight(wx, wz);
    if (wy <= gh) {
      // Binary refine between prevT and t
      float lo = prevT, hi = t;
      for (int it = 0; it < 5; ++it) {
        float mid = 0.5f * (lo + hi);
        float mx = std::clamp(org.x + dir.x * mid, 0.0f, (float)(WORLD_SIZE - 2));
        float mz = std::clamp(org.z + dir.z * mid, 0.0f, (float)(WORLD_SIZE - 2));
        float my = org.y + dir.y * mid;
        if (my <= w.sampleSmoothHeight(mx, mz)) hi = mid;
        else lo = mid;
      }
      float fx = org.x + dir.x * hi;
      float fz = org.z + dir.z * hi;
      outGx = std::clamp((int)std::round(fx), 0, WORLD_SIZE - 1);
      outGz = std::clamp((int)std::round(fz), 0, WORLD_SIZE - 1);
      return true;
    }
    prevT = t;
  }
  return false;
}

void rebuildMinimapCache(const KingdomWorld& w, uint32_t* outPixels) {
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

} // namespace

int main() {
  scePowerSetArmClockFrequency(444);
  scePowerSetBusClockFrequency(222);
  scePowerSetGpuClockFrequency(222);
  scePowerSetGpuXbarClockFrequency(166);

  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
  sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
  sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);

  // Hardware CDRAM double framebuffer
  SceUID fbMemId = sceKernelAllocMemBlock("ReinoFB", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                                          (SceSize)(FB_SLOT_BYTES * 2), nullptr);
  void* fbBase = nullptr;
  sceKernelGetMemBlockBase(fbMemId, &fbBase);
  uint32_t* cdramPtrs[2] = {
    reinterpret_cast<uint32_t*>(fbBase),
    reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(fbBase) + FB_SLOT_BYTES)
  };
  int fbIdx = 0;

  // Cached system-RAM work buffers (eliminates all uncached CDRAM read/write stalls!)
  alignas(64) static uint32_t sysFB[SCREEN_W * SCREEN_H];
  alignas(64) static uint32_t turbo3DBuf[(SCREEN_W / 2) * (SCREEN_H / 2)];
  alignas(64) static uint16_t zBuffer[SCREEN_W * SCREEN_H];
  static uint32_t minimapCache[MINIMAP_SZ * MINIMAP_SZ];

  static KingdomWorld world;
  static Renderer3D renderer;
  static VitaAudioEngine audio;
  static VitaNetManager net;

  renderer.init(zBuffer);
  world.generateNaturalWorld(4219U);
  rebuildMinimapCache(world, minimapCache);
  audio.start();
  int netSelOctet = 3; // 0..3 IP octet selector in STATE_MULTIPLAYER

  // Game state
  ScreenState screen = STATE_TITLE;
  bool appRunning = true;
  bool photoMode = false;
  bool demolishMode = false;
  bool kingMode = false;
  bool horseMounted = false;
  int resDiv = 2; // Default: 480x272 render, composed to 960x544 at a 30 FPS cap
  uint8_t playerColor = 0;
  uint8_t buildRot = 0;
  ToolCategory activeCat = CAT_EDIFICIOS;
  ToolId selectedTool = TOOL_TOWN_CENTER;

  float camX = 192.0f, camZ = 192.0f;
  float camYaw = 0.72f;
  float camPitch = 0.76f;
  float camZoom = 13.5f;

  float kingX = 192.0f, kingZ = 192.0f;
  float kingYaw = 0.0f;
  float kingMovePhase = 0.0f;
  float hoofTimer = 0.0f;

  int activeCityIdx = 0;
  int lastPaintGx = -1, lastPaintGz = -1;
  char toastMsg[64] = "";
  float toastTimer = 0.0f;
  auto showToast = [&](const char* msg) {
    std::snprintf(toastMsg, sizeof(toastMsg), "%s", msg);
    toastTimer = 2.6f;
  };

  auto getToolsInCategory = [&](ToolCategory cat, std::vector<ToolId>& out) {
    out.clear();
    for (int i = 0; i < TOOL_COUNT; ++i) {
      if (kTools[i].cat == cat) out.push_back(kTools[i].id);
    }
  };
  std::vector<ToolId> catTools;
  getToolsInCategory(activeCat, catTools);

  auto placeCurrentAt = [&](int gx, int gz, bool allowPaintOnly) {
    if (net.pvpAliveState != 0 || net.pvpMatchEnded) {
      if (!allowPaintOnly) {
        showToast(net.pvpMatchEnded ? "PARTIDA TERMINADA" :
                  (net.pvpAliveState == 2 ? "MODO ESPECTADOR - NO PUEDES CONSTRUIR" : "ESPERANDO REAPARICION..."));
      }
      return;
    }
    if (allowPaintOnly && (gx == lastPaintGx && gz == lastPaintGz)) return;
    lastPaintGx = gx;
    lastPaintGz = gz;
    if (demolishMode) {
      if (world.demolishAt(gx, gz)) {
        net.sendDemolish(gx, gz);
        net.hostCheckMatchState(world, playerColor, toastMsg, sizeof(toastMsg));
        audio.triggerSfx(2);
        if (!allowPaintOnly) showToast("ELEMENTO DEMOLIDO");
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
      audio.triggerSfx(4);
      char buf[64];
      std::snprintf(buf, sizeof(buf), "CIUDAD FUNDADA: %s", world.cities.back().name);
      showToast(buf);
    } else if (selectedTool == TOOL_WATER) {
      audio.triggerSfx(6);
    } else {
      audio.triggerSfx(1);
    }
  };

  SceCtrlData ctrl{}, prevCtrl{};
  SceTouchData frontTouch{}, backTouch{};
  bool backTouchActive = false;
  float prevBackX = 0.0f, prevBackY = 0.0f;
  bool frontWasDown = false;
  bool rearHudFlash = false;

  uint64_t lastTimeUs = sceKernelGetProcessTimeWide();
  float totalTime = 0.0f;
  float fpsAccum = 0.0f;
  int fpsFrames = 0;
  int currentFps = 60;

  while (appRunning) {
    const int frameStartVcount = sceDisplayGetVcount();
    uint64_t nowUs = sceKernelGetProcessTimeWide();
    float dt = (float)(nowUs - lastTimeUs) * 1e-6f;
    lastTimeUs = nowUs;
    if (dt < 0.001f) dt = 0.016f;
    if (dt > 0.06f) dt = 0.06f;
    totalTime += dt;
    if (toastTimer > 0.0f) toastTimer -= dt;

    fpsAccum += dt;
    ++fpsFrames;
    if (fpsAccum >= 0.5f) {
      currentFps = (int)std::round((float)fpsFrames / fpsAccum);
      fpsAccum = 0.0f;
      fpsFrames = 0;
    }

    prevCtrl = ctrl;
    sceCtrlPeekBufferPositive(0, &ctrl, 1);
    sceTouchPeek(SCE_TOUCH_PORT_FRONT, &frontTouch, 1);
    sceTouchPeek(SCE_TOUCH_PORT_BACK, &backTouch, 1);

    auto justPressed = [&](uint32_t btn) -> bool {
      return (ctrl.buttons & btn) && !(prevCtrl.buttons & btn);
    };

    rearHudFlash = false;

    // ================== INPUT HANDLING ==================
    if (screen == STATE_TITLE) {
      camYaw += dt * 0.16f;
      camPitch = 0.68f;
      camZoom = 16.5f;

      bool touchTap = (frontTouch.reportNum > 0 && !frontWasDown);
      float tx = touchTap ? frontTouch.report[0].x * 0.5f : -1.0f;
      float ty = touchTap ? frontTouch.report[0].y * 0.5f : -1.0f;
      frontWasDown = (frontTouch.reportNum > 0);

      if (justPressed(SCE_CTRL_LEFT)) {
        world.setGameMode(MODE_PEACEFUL);
        net.aiBotEnabled = false;
        audio.triggerSfx(3);
      } else if (justPressed(SCE_CTRL_RIGHT)) {
        world.setGameMode(MODE_COMBAT);
        net.aiBotEnabled = true;
        net.aiRivalMode = true;
        audio.triggerSfx(3);
      }
      if (touchTap && ty >= 204 && ty <= 252) {
        if (tx >= 200 && tx < 480) {
          world.setGameMode(MODE_PEACEFUL);
          net.aiBotEnabled = false;
          audio.triggerSfx(3);
        } else if (tx >= 480 && tx <= 760) {
          world.setGameMode(MODE_COMBAT);
          net.aiBotEnabled = true;
          net.aiRivalMode = true;
          audio.triggerSfx(3);
        }
      }

      bool hitStart  = justPressed(SCE_CTRL_CROSS) || (touchTap && tx >= 270 && tx <= 690 && ty >= 266 && ty <= 310);
      bool hitLoad   = justPressed(SCE_CTRL_TRIANGLE) || (touchTap && tx >= 270 && tx <= 690 && ty >= 318 && ty <= 356);
      bool hitSeed   = justPressed(SCE_CTRL_SQUARE) || (touchTap && tx >= 270 && tx <= 690 && ty >= 364 && ty <= 402);

      if (hitStart) {
        if (world.gameMode == MODE_COMBAT) {
          net.aiBotEnabled = true;
          net.aiRivalMode = true;
        }
        audio.triggerSfx(4);
        screen = STATE_PLAYING;
        showToast(world.gameMode == MODE_COMBAT ? "MULTI + IA RIVAL: PON CUARTELES Y DEFIENDE" : "MODO PACIFICO SOLO - PULSA X PARA CONSTRUIR");
      } else if (hitLoad) {
        if (loadWorldFromVita(world, kingX, kingZ, playerColor)) {
          if (world.gameMode == MODE_COMBAT) world.setGameMode(MODE_PEACEFUL);
          rebuildMinimapCache(world, minimapCache);
          camX = kingX; camZ = kingZ;
          audio.triggerSfx(4);
          screen = STATE_PLAYING;
          showToast("PARTIDA CARGADA (SOLO EN PACIFICO)");
        } else {
          showToast("NO HAY PARTIDA GUARDADA");
        }
      } else if (hitSeed) {
        GameMode savedMode = world.gameMode;
        world.generateNaturalWorld(world.seed + 773U);
        world.setGameMode(savedMode);
        rebuildMinimapCache(world, minimapCache);
        audio.triggerSfx(3);
        showToast("NUEVO VALLE MEDIEVAL GENERADO");
      }
    } else if (screen == STATE_MENU) {
      bool touchTap = (frontTouch.reportNum > 0 && !frontWasDown);
      float tx = touchTap ? frontTouch.report[0].x * 0.5f : -1.0f;
      float ty = touchTap ? frontTouch.report[0].y * 0.5f : -1.0f;
      frontWasDown = (frontTouch.reportNum > 0);

      auto hitMenuBtn = [&](int by) {
        return touchTap && tx >= 290 && tx <= 670 && ty >= by && ty <= by + 35;
      };

      if (justPressed(SCE_CTRL_CIRCLE) || justPressed(SCE_CTRL_START) || hitMenuBtn(122)) {
        screen = STATE_PLAYING;
        audio.triggerSfx(3);
      } else if (justPressed(SCE_CTRL_CROSS) || hitMenuBtn(163)) {
        if (saveWorldToVita(world, kingX, kingZ, playerColor)) {
          showToast("REINO GUARDADO EN UX0:DATA");
          audio.triggerSfx(4);
        } else {
          showToast("ERROR AL GUARDAR");
        }
        screen = STATE_PLAYING;
      } else if (justPressed(SCE_CTRL_TRIANGLE) || hitMenuBtn(204)) {
        if (loadWorldFromVita(world, kingX, kingZ, playerColor)) {
          bool mOk = net.connected || net.aiBotEnabled || (net.role != VitaNetManager::ROLE_OFFLINE);
          if (!mOk && world.gameMode == MODE_COMBAT) world.setGameMode(MODE_PEACEFUL);
          rebuildMinimapCache(world, minimapCache);
          camX = kingX; camZ = kingZ;
          showToast("PARTIDA CARGADA");
          audio.triggerSfx(4);
        } else {
          showToast("SIN GUARDADO PREVIO");
        }
        screen = STATE_PLAYING;
      } else if (justPressed(SCE_CTRL_SQUARE) || hitMenuBtn(245)) {
        bool m = !audio.isMusicEnabled();
        audio.setMusicEnabled(m);
        showToast(m ? "MUSICA MEDIEVAL ACTIVADA" : "MUSICA EN PAUSA");
      } else if (justPressed(SCE_CTRL_SELECT) || hitMenuBtn(286)) {
        playerColor = (uint8_t)((playerColor + 1) % 6);
        audio.triggerSfx(3);
      } else if (hitMenuBtn(327)) {
        if (net.pvpAliveState != 0 || net.pvpMatchEnded) {
          showToast("NO PUEDES CAMBIAR MODO AHORA");
        } else {
          GameMode nxt = (world.gameMode == MODE_COMBAT) ? MODE_PEACEFUL : MODE_COMBAT;
          if (nxt == MODE_COMBAT && !net.connected && net.role == VitaNetManager::ROLE_OFFLINE && !net.aiBotEnabled) {
            net.aiBotEnabled = true;
            net.aiRivalMode = true;
          }
          world.setGameMode(nxt);
          net.sendGameMode(nxt);
          audio.triggerSfx(4);
          showToast(nxt == MODE_COMBAT ? "MODO PELEAS ACTIVO" : "MODO PACIFICO ACTIVADO");
        }
      } else if (justPressed(SCE_CTRL_RTRIGGER) || hitMenuBtn(368)) {
        net.initSystemNet();
        screen = STATE_MULTIPLAYER;
        audio.triggerSfx(3);
      } else if (hitMenuBtn(409)) {
        GameMode savedMode = world.gameMode;
        world.generateNaturalWorld(world.seed + 1337U);
        world.setGameMode(savedMode);
        rebuildMinimapCache(world, minimapCache);
        kingX = 192.0f; kingZ = 192.0f;
        camX = 192.0f; camZ = 192.0f;
        audio.triggerSfx(3);
        showToast("NUEVO MUNDO NATURAL");
        screen = STATE_PLAYING;
      } else if (hitMenuBtn(450)) {
        appRunning = false;
      }
    } else if (screen == STATE_MULTIPLAYER) {
      bool touchTap = (frontTouch.reportNum > 0 && !frontWasDown);
      float tx = touchTap ? frontTouch.report[0].x * 0.5f : -1.0f;
      float ty = touchTap ? frontTouch.report[0].y * 0.5f : -1.0f;
      frontWasDown = (frontTouch.reportNum > 0);

      if (justPressed(SCE_CTRL_LEFT))  netSelOctet = (netSelOctet + 3) % 4;
      if (justPressed(SCE_CTRL_RIGHT)) netSelOctet = (netSelOctet + 1) % 4;
      if (justPressed(SCE_CTRL_UP))    net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 1) & 255);
      if (justPressed(SCE_CTRL_DOWN))  net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 255) & 255);
      if (justPressed(SCE_CTRL_RTRIGGER)) net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 10) & 255);
      if (justPressed(SCE_CTRL_LTRIGGER)) net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 246) & 255);

      bool hitHttp = false;
      if (touchTap) {
        // Room preset / char adjust row (y: 122..154)
        if (ty >= 122 && ty <= 154) {
          if (tx >= 190 && tx <= 284) { net.cycleRoomPreset(-1); audio.triggerSfx(3); }
          else if (tx >= 676 && tx <= 770) { net.cycleRoomPreset(1); audio.triggerSfx(3); }
          else {
            for (int c = 0; c < 4; ++c) {
              int cx = 468 + c * 46;
              if (tx >= cx && tx <= cx + 42) {
                net.adjustRoomSuffixChar(c, 1);
                audio.triggerSfx(3);
              }
            }
          }
        }
        // Select IP octet boxes (y: 204..238)
        if (ty >= 204 && ty <= 238) {
          for (int k = 0; k < 4; ++k) {
            int ox = 250 + k * 120;
            if (tx >= ox && tx <= ox + 96) {
              netSelOctet = k;
              audio.triggerSfx(3);
            }
          }
        }
        // Tactile -10 / -1 / +1 / +10 buttons (y: 244..276)
        if (ty >= 244 && ty <= 276) {
          if (tx >= 250 && tx <= 350) { net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 246) & 255); audio.triggerSfx(3); }
          else if (tx >= 360 && tx <= 460) { net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 255) & 255); audio.triggerSfx(3); }
          else if (tx >= 496 && tx <= 596) { net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 1) & 255); audio.triggerSfx(3); }
          else if (tx >= 606 && tx <= 706) { net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 10) & 255); audio.triggerSfx(3); }
        }
        if (tx >= 566 && tx <= 770 && ty >= 288 && ty <= 328) hitHttp = true;
      }

      bool hitHost = justPressed(SCE_CTRL_CROSS) || (touchTap && tx >= 190 && tx <= 372 && ty >= 288 && ty <= 328);
      bool hitJoin = justPressed(SCE_CTRL_TRIANGLE) || (touchTap && tx >= 378 && tx <= 560 && ty >= 288 && ty <= 328);
      bool hitBot  = justPressed(SCE_CTRL_SQUARE) || (touchTap && tx >= 190 && tx <= 770 && ty >= 338 && ty <= 374);
      bool hitDisc = (touchTap && tx >= 190 && tx <= 474 && ty >= 384 && ty <= 422);
      bool hitBack = justPressed(SCE_CTRL_CIRCLE) || justPressed(SCE_CTRL_START) || (touchTap && tx >= 486 && tx <= 770 && ty >= 384 && ty <= 422);

      if (hitHost) {
        if (net.startHostLan()) { audio.triggerSfx(4); showToast("HOST CROSSPLAY LAN LISTO (19450)"); }
        else showToast(net.statusMsg);
      } else if (hitJoin) {
        if (net.startJoinTcp()) { audio.triggerSfx(3); screen = STATE_PLAYING; showToast(net.statusMsg); }
        else showToast(net.statusMsg);
      } else if (hitHttp) {
        if (net.startJoinHttpServer()) { audio.triggerSfx(3); screen = STATE_PLAYING; showToast(net.statusMsg); }
        else showToast(net.statusMsg);
      } else if (hitBot) {
        net.aiBotEnabled = !net.aiBotEnabled;
        net.aiRivalMode = true;
        if (net.aiBotEnabled) {
          net.peers[0].x = std::clamp(camX + 20.0f, 8.0f, (float)(WORLD_SIZE - 10));
          net.peers[0].z = std::clamp(camZ - 18.0f, 8.0f, (float)(WORLD_SIZE - 10));
          net.aiGoalX = net.peers[0].x;
          net.aiGoalZ = net.peers[0].z;
          net.aiCityGx = -1;
          net.aiCityGz = -1;
          audio.triggerSfx(4);
          showToast(world.gameMode == MODE_COMBAT ? "IA RIVAL ACTIVA (FUNDARA CIUDAD)" : "ALIADO IA EN EL REINO");
        } else {
          if (net.role == VitaNetManager::ROLE_OFFLINE) {
            net.clearPeers();
            if (world.gameMode == MODE_COMBAT) world.setGameMode(MODE_PEACEFUL);
          }
          showToast("IA BOT DESACTIVADO (PACIFICO EN SOLO)");
        }
      } else if (hitDisc) {
        net.disconnect();
        net.aiBotEnabled = false;
        if (world.gameMode == MODE_COMBAT) world.setGameMode(MODE_PEACEFUL);
        showToast("DESCONECTADO (PACIFICO EN SOLO)");
      } else if (hitBack) {
        screen = STATE_PLAYING;
        audio.triggerSfx(3);
      }
    } else {
      // STATE_PLAYING
      float rx = applyStickCurve(ctrl.rx);
      float ry = applyStickCurve(ctrl.ry);
      camYaw -= rx * 2.1f * dt;
      camPitch = std::clamp(camPitch + ry * 1.4f * dt, 0.44f, 1.31f);

      if (!kingMode) {
        if (ctrl.buttons & SCE_CTRL_LTRIGGER) camZoom = std::min(22.0f, camZoom + 10.0f * dt);
        if (ctrl.buttons & SCE_CTRL_RTRIGGER) camZoom = std::max(6.0f, camZoom - 10.0f * dt);
      } else {
        if (ctrl.buttons & SCE_CTRL_RTRIGGER) {
          camZoom -= 8.0f * dt;
          if (camZoom < 6.0f) camZoom = 16.5f;
        }
      }

      if (justPressed(SCE_CTRL_SQUARE)) {
        photoMode = !photoMode;
        audio.triggerSfx(3);
        if (!photoMode) showToast("HUD RESTAURADO");
      }

      if (net.pvpMatchEnded) {
        if (justPressed(SCE_CTRL_CROSS)) {
          net.sendRematch(world, playerColor);
          audio.triggerSfx(4);
          showToast("INICIANDO REVANCHA...");
        } else if (justPressed(SCE_CTRL_CIRCLE)) {
          net.disconnect();
          net.aiBotEnabled = false;
          world.setGameMode(MODE_PEACEFUL);
          audio.triggerSfx(3);
          showToast("SALISTE DE LA SALA");
        }
      }

      if (justPressed(SCE_CTRL_START)) {
        if ((ctrl.buttons & (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER)) != 0) {
          screen = STATE_MENU;
          audio.triggerSfx(3);
        } else if (net.pvpAliveState != 0 || net.pvpMatchEnded) {
          kingMode = false;
          horseMounted = false;
          showToast(net.pvpMatchEnded ? "PARTIDA TERMINADA" :
                    (net.pvpAliveState == 2 ? "MODO ESPECTADOR" : "ESPERANDO REAPARICION"));
        } else {
          kingMode = !kingMode;
          if (kingMode) {
            int kx = std::clamp((int)std::round(camX), 2, WORLD_SIZE - 3);
            int kz = std::clamp((int)std::round(camZ), 2, WORLD_SIZE - 3);
            if (!world.isBlockedForKing((float)kx, (float)kz, (float)kx, (float)kz)) {
              kingX = (float)kx; kingZ = (float)kz;
            }
            camZoom = std::clamp(camZoom, 7.5f, 12.0f);
            showToast("MODO REY (SELECT: CABALLO / L: GALOPE)");
          } else {
            horseMounted = false;
            showToast("MODO ARQUITECTO");
          }
          audio.triggerSfx(3);
        }
      }

      if (justPressed(SCE_CTRL_SELECT)) {
        if (kingMode && net.pvpAliveState == 0 && !net.pvpMatchEnded) {
          horseMounted = !horseMounted;
          audio.triggerSfx(5);
          showToast(horseMounted ? "MONTADO EN EL CABALLO REAL" : "DESMONTADO A PIE");
        } else {
          screen = STATE_MENU;
          audio.triggerSfx(3);
        }
      }

      if (!net.pvpMatchEnded && justPressed(SCE_CTRL_CIRCLE)) {
        if (photoMode) {
          photoMode = false;
        } else if (!kingMode && net.pvpAliveState == 0) {
          demolishMode = !demolishMode;
          audio.triggerSfx(3);
          showToast(demolishMode ? "MODO DEMOLICION ACTIVO" : "MODO CONSTRUCCION");
        }
      }

      if (!net.pvpMatchEnded && net.pvpAliveState == 0 && justPressed(SCE_CTRL_TRIANGLE) && !kingMode) {
        buildRot = (uint8_t)((buildRot + 1) & 3);
        audio.triggerSfx(3);
      }

      // Camera-aligned axes for Left Stick & tile nudging
      float fwdX = -std::sin(camYaw);
      float fwdZ = -std::cos(camYaw);
      float rightX = std::cos(camYaw);
      float rightZ = -std::sin(camYaw);

      // D-Pad: Hold L+D-Pad nudges cursor 1 EXACT tile; normal D-Pad switches category/tool!
      if (!kingMode) {
        if ((ctrl.buttons & SCE_CTRL_LTRIGGER) != 0) {
          int sx = 0, sz = 0;
          if (justPressed(SCE_CTRL_UP)) sz = -1;
          else if (justPressed(SCE_CTRL_DOWN)) sz = 1;
          else if (justPressed(SCE_CTRL_LEFT)) sx = -1;
          else if (justPressed(SCE_CTRL_RIGHT)) sx = 1;
          if (sx != 0 || sz != 0) {
            // Snap direction to nearest grid cardinal relative to camera
            float wx = rightX * sx - fwdX * sz;
            float wz = rightZ * sx - fwdZ * sz;
            if (std::fabs(wx) > std::fabs(wz)) camX = std::round(camX) + (wx > 0 ? 1.0f : -1.0f);
            else camZ = std::round(camZ) + (wz > 0 ? 1.0f : -1.0f);
            audio.triggerSfx(3);
          }
        } else {
          if (justPressed(SCE_CTRL_UP) || justPressed(SCE_CTRL_DOWN)) {
            int dir = justPressed(SCE_CTRL_DOWN) ? 1 : -1;
            activeCat = (ToolCategory)(((int)activeCat + dir + 4) % 4);
            getToolsInCategory(activeCat, catTools);
            selectedTool = catTools[0];
            demolishMode = false;
            audio.triggerSfx(3);
          }
          if (justPressed(SCE_CTRL_LEFT) || justPressed(SCE_CTRL_RIGHT)) {
            int dir = justPressed(SCE_CTRL_RIGHT) ? 1 : -1;
            int curIdx = 0;
            for (size_t i = 0; i < catTools.size(); ++i) {
              if (catTools[i] == selectedTool) { curIdx = (int)i; break; }
            }
            curIdx = (curIdx + dir + (int)catTools.size()) % (int)catTools.size();
            selectedTool = catTools[curIdx];
            demolishMode = false;
            audio.triggerSfx(3);
          }
        }
      } else {
        if (!world.cities.empty() && (justPressed(SCE_CTRL_LEFT) || justPressed(SCE_CTRL_RIGHT))) {
          int dir = justPressed(SCE_CTRL_RIGHT) ? 1 : -1;
          activeCityIdx = (activeCityIdx + dir + (int)world.cities.size()) % (int)world.cities.size();
          const City& c = world.cities[activeCityIdx];
          float tx = (float)c.gx, tz = (float)c.gz + 1.4f;
          if (!world.isBlockedForKing(tx, tz, tx, tz)) { kingX = tx; kingZ = tz; }
          else { kingX = (float)c.gx; kingZ = (float)c.gz + 2.2f; }
          audio.triggerSfx(4);
          char buf[64];
          std::snprintf(buf, sizeof(buf), "VIAJE A %s", c.name);
          showToast(buf);
        }
      }

      // Left Stick
      float lx = -applyStickCurve(ctrl.lx); // Vita horizontal axis corrected: right input moves world-right.
      float ly = applyStickCurve(ctrl.ly);

      if (kingMode) {
        float moveX = rightX * lx - fwdX * ly;
        float moveZ = rightZ * lx - fwdZ * ly;
        float mag = std::hypot(moveX, moveZ);
        if (mag > 0.04f) {
          moveX /= mag; moveZ /= mag;
          bool galloping = horseMounted && ((ctrl.buttons & SCE_CTRL_LTRIGGER) != 0);
          float speed = horseMounted ? (galloping ? 10.5f : 6.6f) : 3.6f;
          float stepX = moveX * speed * dt;
          float stepZ = moveZ * speed * dt;
          if (!world.isBlockedForKing(kingX + stepX, kingZ, kingX, kingZ)) kingX += stepX;
          if (!world.isBlockedForKing(kingX, kingZ + stepZ, kingX, kingZ)) kingZ += stepZ;
          kingYaw = std::atan2(moveX, moveZ);
          kingMovePhase += dt * (galloping ? 16.0f : (horseMounted ? 11.0f : 8.5f));
          if (horseMounted) {
            hoofTimer -= dt;
            if (hoofTimer <= 0.0f) { audio.triggerSfx(5); hoofTimer = galloping ? 0.22f : 0.34f; }
          }
        }
        camX = kingX;
        camZ = kingZ;
      } else {
        float panSpeed = (7.2f + camZoom * 0.38f) * dt;
        camX += (rightX * lx - fwdX * ly) * panSpeed;
        camZ += (rightZ * lx - fwdZ * ly) * panSpeed;
      }

      // Rear Touchpad (pan + right-edge zoom)
      if (backTouch.reportNum > 0) {
        float bx = (float)backTouch.report[0].x * 0.5f;
        float by = (float)backTouch.report[0].y * 0.5f;
        rearHudFlash = true;
        if (backTouchActive) {
          float dx = bx - prevBackX;
          float dy = by - prevBackY;
          if (bx > 840.0f) {
            camZoom = std::clamp(camZoom + dy * 0.045f, 6.0f, 22.0f);
          } else if (!kingMode) {
            float sens = 0.030f * (camZoom * 0.07f + 0.6f);
            camX -= (rightX * dx + fwdX * dy) * sens;
            camZ -= (rightZ * dx + fwdZ * dy) * sens;
          } else {
            camYaw -= dx * 0.008f;
          }
        }
        prevBackX = bx; prevBackY = by;
        backTouchActive = true;
      } else {
        backTouchActive = false;
      }

      camX = std::clamp(camX, 2.0f, (float)(WORLD_SIZE - 3));
      camZ = std::clamp(camZ, 2.0f, (float)(WORLD_SIZE - 3));

      // Place / Continuous Paint with Cross (X) OR Sword Slash in King Mode
      if (!net.pvpMatchEnded && net.pvpAliveState == 0) {
        if (!kingMode) {
          if (justPressed(SCE_CTRL_CROSS)) {
            lastPaintGx = -1; lastPaintGz = -1;
            int gx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
            int gz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);
            placeCurrentAt(gx, gz, false);
          } else if ((ctrl.buttons & SCE_CTRL_CROSS) != 0 && (selectedTool <= TOOL_ELEV_DOWN || demolishMode)) {
            int gx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
            int gz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);
            placeCurrentAt(gx, gz, true);
          }
        } else if (justPressed(SCE_CTRL_CROSS)) {
          int res = world.kingSwordStrike(kingX, kingZ, kingYaw, playerColor);
          bool hitKing = false;
          if (net.isRealMultiplayer() && world.gameMode == MODE_COMBAT) {
            for (int p = 0; p < VitaNetManager::MAX_PEERS; ++p) {
              if (net.aiBotEnabled && p == VitaNetManager::MAX_PEERS - 1) continue;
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
          audio.triggerSfx((res > 0 || hitKing) ? 7 : 3);
          if (res >= 10) showToast("ENEMIGO DERROTADO! (+10 VIDA)");
        }
      }

      // Front Touchscreen (HUD tabs/tools/actions + accurate 3D raymarch terrain targeting)
      bool isDown = (frontTouch.reportNum > 0);
      bool justTapped = (isDown && !frontWasDown);
      if (isDown) {
        float fx = (float)frontTouch.report[0].x * 0.5f;
        float fy = (float)frontTouch.report[0].y * 0.5f;
        bool handledUi = false;

        if (justTapped) {
          if (net.pvpMatchEnded) {
            if (fy >= 312.0f && fy <= 360.0f) {
              if (fx >= 256.0f && fx <= 470.0f) {
                net.sendRematch(world, playerColor);
                audio.triggerSfx(4);
                showToast("INICIANDO REVANCHA...");
              } else if (fx >= 490.0f && fx <= 704.0f) {
                net.disconnect();
                net.aiBotEnabled = false;
                world.setGameMode(MODE_PEACEFUL);
                audio.triggerSfx(3);
                showToast("SALISTE DE LA SALA");
              }
            }
            handledUi = true;
          } else if (!photoMode) {
            // Top bar buttons
            if (fy <= 48.0f) {
              if (fx >= 442 && fx <= 522) { // SALA Multiplayer modal
                net.initSystemNet();
                screen = STATE_MULTIPLAYER;
                audio.triggerSfx(3);
                handledUi = true;
              } else if (fx >= 530 && fx <= 618) { // Resolution toggle (both modes capped at 30 FPS)
                resDiv = (resDiv == 1) ? 2 : 1;
                audio.triggerSfx(3);
                showToast(resDiv == 2 ? "MODO 30FPS ESTABLE 480X272" : "MODO HD 960X544 (30FPS) ");
                handledUi = true;
              } else if (fx >= 624 && fx <= 708) { // REY toggle
                if (net.pvpAliveState != 0) {
                  showToast(net.pvpAliveState == 2 ? "MODO ESPECTADOR" : "ESPERANDO REAPARICION");
                } else {
                  kingMode = !kingMode;
                  if (kingMode) {
                    int kx = std::clamp((int)std::round(camX), 2, WORLD_SIZE - 3);
                    int kz = std::clamp((int)std::round(camZ), 2, WORLD_SIZE - 3);
                    if (!world.isBlockedForKing((float)kx, (float)kz, (float)kx, (float)kz)) {
                      kingX = (float)kx; kingZ = (float)kz;
                    }
                  } else horseMounted = false;
                  audio.triggerSfx(3);
                }
                handledUi = true;
              } else if (fx >= 714 && fx <= 796) { // DEMOL / CABALLO
                if (net.pvpAliveState != 0) {
                  showToast("ACCION BLOQUEADA");
                } else if (kingMode) {
                  horseMounted = !horseMounted;
                  audio.triggerSfx(5);
                } else {
                  demolishMode = !demolishMode;
                  audio.triggerSfx(3);
                }
                handledUi = true;
              } else if (fx >= 802 && fx <= 866) { // MENU
                screen = STATE_MENU;
                audio.triggerSfx(3);
                handledUi = true;
              }
            }

            // Bottom HUD bar (y >= 426)
            if (!handledUi && net.pvpAliveState == 0 && !kingMode && fy >= 426.0f) {
              if (fy <= 462.0f) {
                for (int c = 0; c < 4; ++c) {
                  float x0 = 10.0f + c * 116.0f;
                  if (fx >= x0 && fx <= x0 + 110.0f) {
                    activeCat = (ToolCategory)c;
                    getToolsInCategory(activeCat, catTools);
                    selectedTool = catTools[0];
                    demolishMode = false;
                    audio.triggerSfx(3);
                    handledUi = true;
                    break;
                  }
                }
                if (!handledUi && fx >= 718 && fx <= 828) { // Touch PONER [X] button
                  int gx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
                  int gz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);
                  placeCurrentAt(gx, gz, false);
                  handledUi = true;
                }
                if (!handledUi && fx >= 834 && fx <= 950) { // Touch ROT [T] button
                  buildRot = (uint8_t)((buildRot + 1) & 3);
                  audio.triggerSfx(3);
                  handledUi = true;
                }
              } else {
                for (size_t i = 0; i < catTools.size(); ++i) {
                  float x0 = 10.0f + (float)i * 117.0f;
                  if (fx >= x0 && fx <= x0 + 113.0f) {
                    selectedTool = catTools[i];
                    demolishMode = false;
                    audio.triggerSfx(3);
                    handledUi = true;
                    break;
                  }
                }
              }
            } else if (!handledUi && net.pvpAliveState == 0 && kingMode && fy >= 472.0f && fx >= 780.0f && fx <= 948.0f) {
              int res = world.kingSwordStrike(kingX, kingZ, kingYaw, playerColor);
              bool hitKing = false;
              if (net.isRealMultiplayer() && world.gameMode == MODE_COMBAT) {
                for (int p = 0; p < VitaNetManager::MAX_PEERS; ++p) {
                  if (net.aiBotEnabled && p == VitaNetManager::MAX_PEERS - 1) continue;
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
              audio.triggerSfx((res > 0 || hitKing) ? 7 : 3);
              if (res >= 10) showToast("ENEMIGO DERROTADO! (+10 VIDA)");
              handledUi = true;
            }
          } else {
            photoMode = false;
            handledUi = true;
          }
        }

        // Raymarch 3D terrain tap: snap cursor cleanly onto tapped tile; double-tap same tile builds!
        if (!handledUi && !net.pvpMatchEnded && net.pvpAliveState == 0 && !kingMode && fy > 50.0f && fy < 424.0f) {
          Vec3 rOrg, rDir;
          renderer.screenToRay(fx, fy, rOrg, rDir);
          int hitGx = 0, hitGz = 0;
          if (raymarchTerrain(world, rOrg, rDir, hitGx, hitGz)) {
            int curGx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
            int curGz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);
            if (justTapped && hitGx == curGx && hitGz == curGz) {
              placeCurrentAt(hitGx, hitGz, false);
            } else if (!justTapped && (selectedTool <= TOOL_WATER || demolishMode)) {
              camX = (float)hitGx; camZ = (float)hitGz;
              placeCurrentAt(hitGx, hitGz, true);
            } else if (justTapped) {
              camX = (float)hitGx;
              camZ = (float)hitGz;
              audio.triggerSfx(3);
            }
          }
        }
      }
      frontWasDown = isDown;
    }

    world.updateVillagers(dt);
    bool multiCombatAllowed = net.connected || net.aiBotEnabled || (net.role != VitaNetManager::ROLE_OFFLINE);
    if (!multiCombatAllowed && world.gameMode == MODE_COMBAT) {
      world.setGameMode(MODE_PEACEFUL);
    }
    if (screen == STATE_PLAYING) {
      bool kingHurt = false, kingDefeated = false, towerVolley = false, buildingCollapsed = false;
      world.updateCombat(dt, kingMode ? kingX : camX, kingMode ? kingZ : camZ,
                         kingMode && (net.pvpAliveState == 0) && !net.pvpMatchEnded,
                         playerColor, multiCombatAllowed,
                         kingHurt, kingDefeated, towerVolley, buildingCollapsed);
      if (buildingCollapsed) {
        rebuildMinimapCache(world, minimapCache);
        net.hostCheckMatchState(world, playerColor, toastMsg, sizeof(toastMsg));
        audio.triggerSfx(2);
        showToast("EDIFICIO DERRUMBADO!");
      }
      if (kingDefeated) {
        if (net.isRealMultiplayer()) {
          kingMode = false;
          horseMounted = false;
          char sdNotice[64] = "";
          net.sendSelfDead(world, playerColor, sdNotice, sizeof(sdNotice));
          audio.triggerSfx(8);
          showToast(sdNotice[0] ? sdNotice : "CAISTE! REAPARECIENDO EN 30S");
        } else {
          kingX = 192.0f; kingZ = 192.0f;
          camX = 192.0f; camZ = 192.0f;
          audio.triggerSfx(8);
          showToast("HERIDO EN BATALLA - REGRESAS CON 100 HP");
        }
      } else if (kingHurt) {
        audio.triggerSfx(8);
      } else if (towerVolley) {
        audio.triggerSfx(7);
      }
    }

    bool netWorldReset = false;
    char netNotice[64] = "";
    if (net.update(dt, world, kingMode ? kingX : camX, kingMode ? kingZ : camZ, playerColor, kingMode,
                   netWorldReset, netNotice, sizeof(netNotice), horseMounted, kingYaw, world.swordSwingTimer > 0.0f)) {
      rebuildMinimapCache(world, minimapCache);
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
      audio.triggerSfx(4);
    }
    if (net.isRealMultiplayer() && world.gameMode == MODE_COMBAT && net.pvpAliveState == 0) {
      if (net.pvpHp < world.kingHp) world.kingHp = net.pvpHp;
    }

    // ================== 3D RENDERING (IN CACHED RAM) ==================
    float targetH = world.sampleSmoothHeight(camX, camZ) + (kingMode ? 0.55f : 0.0f);
    Vec3 targetPos{camX, targetH, camZ};
    float horizDist = camZoom * std::cos(camPitch);
    float vertDist = camZoom * std::sin(camPitch);
    Vec3 eyePos{
      targetPos.x + std::sin(camYaw) * horizDist,
      targetPos.y + vertDist,
      targetPos.z + std::cos(camYaw) * horizDist
    };

    float farFog = 18.0f + camZoom * 1.25f;
    uint32_t* target3D = (resDiv == 2) ? turbo3DBuf : sysFB;
    renderer.beginFrame(target3D, resDiv, eyePos, targetPos, farFog);

    int cursorGx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
    int cursorGz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);

    // Vita software rasterizer: bound visible tiles to reduce CPU raster work.
    int visRad = std::clamp((int)(camZoom * 0.42f) + 5, 8, 12);
    int minX = std::max(0, cursorGx - visRad);
    int maxX = std::min(WORLD_SIZE - 2, cursorGx + visRad);
    int minZ = std::max(0, cursorGz - visRad);
    int maxZ = std::min(WORLD_SIZE - 2, cursorGz + visRad);

    auto cornerH = [&](int vx, int vz) -> float {
      float s = world.getHeight(vx, vz) + world.getHeight(vx - 1, vz)
              + world.getHeight(vx, vz - 1) + world.getHeight(vx - 1, vz - 1);
      return s * 0.25f;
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
        if (tt == TILE_WATER) {
          h00 = h10 = h01 = h11 = WATER_Y;
        } else {
          h00 = cornerH(gx, gz);
          h10 = cornerH(gx + 1, gz);
          h01 = cornerH(gx, gz + 1);
          h11 = cornerH(gx + 1, gz + 1);
        }

        ColorRGB tileCol = getTileBaseColor(tt, gx, gz, totalTime);
        uint8_t tint = 0;
        if (screen == STATE_PLAYING && !kingMode && !photoMode && gx == cursorGx && gz == cursorGz) {
          tint = demolishMode ? 2 : 1;
        }

        Vec3 v00{x0, h00, z0}, v10{x1, h10, z0};
        Vec3 v01{x0, h01, z1}, v11{x1, h11, z1};
        renderer.drawTri3D(v00, v01, v11, tileCol, false, tint);
        renderer.drawTri3D(v00, v11, v10, tileCol, false, tint);
      }
    }

    // Draw visible buildings & wild flora
    for (int gz = minZ; gz <= maxZ; ++gz) {
      for (int gx = minX; gx <= maxX; ++gx) {
        int id = KingdomWorld::idx(gx, gz);
        ObjKind ok = (ObjKind)world.objKind[id];
        if (ok == OBJ_NONE) continue;
        float gh = world.getHeight(gx, gz);
        if (!renderer.isPointVisible({(float)gx, gh + 0.5f, (float)gz}, 2.2f)) continue;

        uint8_t tint = (screen == STATE_PLAYING && !kingMode && !photoMode && demolishMode && gx == cursorGx && gz == cursorGz) ? 2 : 0;
        drawObject3D(renderer, ok, {(float)gx, gh, (float)gz}, world.objRot[id], world.objColor[id], totalTime, tint);
        if (world.objHp[id] < world.objMaxHp[id]) {
          drawBuildingHpBar3D(renderer, (float)gx, gh, (float)gz, world.objHp[id], world.objMaxHp[id], world.objColor[id]);
        }
      }
    }

    // Villagers
    for (const auto& v : world.villagers) {
      if (v.x < (float)minX || v.x > (float)maxX || v.z < (float)minZ || v.z > (float)maxZ) continue;
      float gh = world.sampleSmoothHeight(v.x, v.z);
      if (!renderer.isPointVisible({v.x, gh + 0.3f, v.z}, 1.2f)) continue;
      drawVillager3D(renderer, v, gh);
    }

    // Soldiers (Modo Peleas: desde Cuarteles y Galerías de Tiro)
    for (const auto& sd : world.soldiers) {
      if (sd.x < (float)minX - 2.0f || sd.x > (float)maxX + 2.0f ||
          sd.z < (float)minZ - 2.0f || sd.z > (float)maxZ + 2.0f) continue;
      float gh = world.sampleSmoothHeight(sd.x, sd.z);
      if (renderer.isPointVisible({sd.x, gh + 0.5f, sd.z}, 1.5f)) {
        drawSoldier3D(renderer, sd, gh, playerColor);
      }
    }

    // Cursor 3D + Preview OR King + Royal Warhorse
    if (screen == STATE_PLAYING) {
      if (kingMode) {
        float kh = world.sampleSmoothHeight(kingX, kingZ);
        drawKingAndHorse3D(renderer, kingX, kh, kingZ, kingYaw, horseMounted, kingMovePhase, playerColor);
        drawKingSwordSlash3D(renderer, kingX, kh, kingZ, kingYaw, world.swordSwingTimer);
      } else if (!photoMode) {
        float c00 = cornerH(cursorGx, cursorGz),     c10 = cornerH(cursorGx + 1, cursorGz);
        float c01 = cornerH(cursorGx, cursorGz + 1), c11 = cornerH(cursorGx + 1, cursorGz + 1);
        if ((TileType)world.tileType[KingdomWorld::idx(cursorGx, cursorGz)] == TILE_WATER) {
          c00 = c10 = c01 = c11 = WATER_Y;
        }
        renderer.drawGroundCursor((float)cursorGx, (float)cursorGz, c00, c10, c01, c11,
                                  (float)(buildRot & 3) * 1.5707963f, demolishMode);
        if (!demolishMode && kTools[selectedTool].obj != OBJ_NONE) {
          float gh = world.getHeight(cursorGx, cursorGz);
          drawObject3D(renderer, kTools[selectedTool].obj, {(float)cursorGx, gh + 0.05f, (float)cursorGz},
                       buildRot, playerColor, totalTime, 1);
        }
      }
    }

    // Remote Multiplayer Allies (WEB / VITA / 3DS / WIIU)
    for (int p = 0; p < VitaNetManager::MAX_PEERS; ++p) {
      if (!net.peers[p].active) continue;
      float py = world.sampleSmoothHeight(net.peers[p].x, net.peers[p].z);
      if (renderer.isPointVisible({net.peers[p].x, py + 0.8f, net.peers[p].z}, 2.0f)) {
        drawTeammateMarker3D(renderer, net.peers[p], py, totalTime);
      }
    }

    // Blit 480x272 turbo buffer to 960x544 sysFB if in Turbo mode (no-op in HD mode!)
    renderer.composeToSysFB(sysFB);

    // ================== 2D HUD OVERLAY (CRISP 960x544 IN CACHED RAM) ==================
    const uint32_t colPanel   = rgba(24, 18, 13);
    const uint32_t colPanelHi = rgba(44, 33, 22);
    const uint32_t colGold    = rgba(232, 188, 76);
    const uint32_t colGoldHi  = rgba(255, 226, 128);
    const uint32_t colGoldDim = rgba(124, 92, 38);
    const uint32_t colCream   = rgba(246, 234, 204);
    const uint32_t colCrimson = rgba(188, 46, 38);
    const uint32_t colGreen   = rgba(66, 148, 68);

    if (screen == STATE_TITLE) {
      drawMedievalPanel(sysFB, 170, 62, 620, 412, colPanel, colGold, colGoldDim, 238);
      drawCrownIcon(sysFB, 470, 74, colGoldHi, colCrimson);
      drawTextCentered(sysFB, SCREEN_W / 2, 98, "REINO DE BOLSILLO", colGoldHi, 4);
      drawTextCentered(sysFB, SCREEN_W / 2, 142, "CONSTRUCTOR MEDIEVAL 3D - PS VITA", colCream, 2);
      drawRect(sysFB, 220, 166, 520, 2, colGold);
      drawTextCentered(sysFB, SCREEN_W / 2, 178, "ELIGE EL MODO ANTES DE EMPEZAR (DPAD IZQ / DER):", rgba(226, 208, 170), 2);

      bool isCombat = (world.gameMode == MODE_COMBAT);
      drawMedievalPanel(sysFB, 208, 204, 260, 48,
                        !isCombat ? rgba(36, 84, 42) : colPanelHi,
                        !isCombat ? colGoldHi : colGoldDim, colGoldDim, 244);
      drawTextCentered(sysFB, 338, 212, "SOLO (PACIFICO)", !isCombat ? colGoldHi : colCream, 2);
      drawTextCentered(sysFB, 338, 232, "SIN COMBATE EN SOLO", rgba(206, 228, 198), 1);

      drawMedievalPanel(sysFB, 492, 204, 260, 48,
                        isCombat ? rgba(114, 34, 30) : colPanelHi,
                        isCombat ? colGoldHi : colGoldDim, colGoldDim, 244);
      drawTextCentered(sysFB, 622, 212, "PELEAS (MULTI+IA)", isCombat ? colGoldHi : colCream, 2);
      drawTextCentered(sysFB, 622, 232, "CUARTELES Y CIUDAD IA", rgba(246, 198, 190), 1);

      drawMedievalPanel(sysFB, 270, 266, 420, 44, rgba(102, 46, 24), colGoldHi, colGold, 248);
      drawVitaButtonIcon(sysFB, 290, 279, 'X', colGoldHi);
      drawText(sysFB, 324, 280, "EMPEZAR NUEVO REINO", colGoldHi, 2);

      bool hasSave = saveFileExists();
      drawMedievalPanel(sysFB, 270, 318, 420, 38, colPanelHi, hasSave ? colGold : rgba(110, 98, 82), colGoldDim, 236);
      drawVitaButtonIcon(sysFB, 290, 328, 'T', hasSave ? colGreen : rgba(110, 98, 82));
      drawText(sysFB, 324, 330, hasSave ? "CARGAR REINO GUARDADO" : "SIN PARTIDA GUARDADA", hasSave ? colCream : rgba(140, 128, 114), 2);

      drawMedievalPanel(sysFB, 270, 364, 420, 38, colPanelHi, colGold, colGoldDim, 236);
      drawVitaButtonIcon(sysFB, 290, 374, 'S', colGold);
      drawText(sysFB, 324, 376, "CAMBIAR SEMILLA DEL VALLE", colCream, 2);

      drawTextCentered(sysFB, SCREEN_W / 2, 424, "STICK DER: CAMARA | PANEL TRASERO: MOVER Y ZOOM", rgba(210, 194, 158), 2);
    } else if (screen == STATE_MENU) {
      drawMedievalPanel(sysFB, 260, 62, 440, 442, colPanel, colGold, colGoldDim, 244);
      drawTextCentered(sysFB, SCREEN_W / 2, 78, "MENU DEL REINO", colGoldHi, 3);
      drawRect(sysFB, 290, 108, 380, 2, colGold);

      auto menuBtn = [&](int y, const char* txt, char sym, uint32_t borderCol) {
        drawBoxBorder(sysFB, 290, y, 380, 34, colPanelHi, borderCol, 246);
        if (sym) drawVitaButtonIcon(sysFB, 304, y + 8, sym, borderCol);
        drawText(sysFB, 334, y + 10, txt, colCream, 2);
      };
      menuBtn(122, "VOLVER AL REINO", 'O', colGold);
      menuBtn(163, "GUARDAR PARTIDA (UX0)", 'X', colGreen);
      menuBtn(204, "CARGAR PARTIDA", 'T', colGold);
      menuBtn(245, audio.isMusicEnabled() ? "MUSICA: ACTIVADA" : "MUSICA: EN PAUSA", 'S', colGold);

      char colLbl[40];
      static const char* kColNames[6] = {"ROJO", "AZUL", "ORO", "VERDE", "PURPURA", "NARANJA"};
      std::snprintf(colLbl, sizeof(colLbl), "ESTANDARTE: %s", kColNames[playerColor % 6]);
      menuBtn(286, colLbl, 0, colGoldHi);
      ColorRGB bc = getPlayerBannerColor(playerColor);
      drawRect(sysFB, 628, 292, 24, 22, rgba(bc.r, bc.g, bc.b));

      menuBtn(327, world.gameMode == MODE_COMBAT ? "MODO: PELEAS (CAMBIAR)" : "MODO: PACIFICO (CAMBIAR)", 0,
              world.gameMode == MODE_COMBAT ? colCrimson : colGreen);
      menuBtn(368, "SALA MULTIJUGADOR WI-FI", 0, colGreen);
      menuBtn(409, "GENERAR NUEVO MUNDO", 0, colGold);
      menuBtn(450, "SALIR AL LIVEAREA", 0, colCrimson);
    } else if (screen == STATE_MULTIPLAYER) {
      drawMedievalPanel(sysFB, 140, 40, 680, 464, colPanel, colGold, colGoldDim, 246);
      drawTextCentered(sysFB, SCREEN_W / 2, 54, "CROSSPLAY: WEB / PS VITA / 3DS / WII U", colGoldHi, 2);
      drawRect(sysFB, 180, 78, 600, 2, colGold);

      char hostBuf[96];
      std::snprintf(hostBuf, sizeof(hostBuf), "TU IP VITA: %s   |   ESTADO: %s", net.localIp, net.statusMsg);
      drawTextCentered(sysFB, SCREEN_W / 2, 90, hostBuf, net.connected ? colGreen : colGoldHi, 2);

      // Room code selector (toca [<] / [>] o las 4 letras de VITA-XXXX)
      drawBoxBorder(sysFB, 190, 122, 94, 32, colPanelHi, colGold, 244);
      drawTextCentered(sysFB, 237, 130, "< SALA", colCream, 2);

      drawBoxBorder(sysFB, 294, 122, 166, 32, rgba(44, 32, 20), colGoldDim, 244);
      char prefixBuf[16];
      std::snprintf(prefixBuf, sizeof(prefixBuf), "%.5s", net.roomCode);
      drawTextCentered(sysFB, 377, 130, prefixBuf, colGoldHi, 2);

      for (int c = 0; c < 4; ++c) {
        int cx = 468 + c * 46;
        drawBoxBorder(sysFB, cx, 122, 42, 32, rgba(92, 56, 22), colGoldHi, 248);
        char chStr[2] = {net.roomCode[5 + c] ? net.roomCode[5 + c] : '0', '\0'};
        drawTextCentered(sysFB, cx + 21, 130, chStr, colGoldHi, 2);
      }

      drawBoxBorder(sysFB, 676, 122, 94, 32, colPanelHi, colGold, 244);
      drawTextCentered(sysFB, 723, 130, "SALA >", colCream, 2);

      drawTextCentered(sysFB, SCREEN_W / 2, 174, "IP ANFITRION / PC SERVIDOR (DPAD O TACTIL):", rgba(212, 196, 160), 2);
      for (int k = 0; k < 4; ++k) {
        int ox = 250 + k * 120;
        bool sel = (netSelOctet == k);
        drawBoxBorder(sysFB, ox, 204, 96, 34, sel ? rgba(110, 68, 24) : colPanelHi,
                      sel ? colGoldHi : colGoldDim, 248);
        char ob[8];
        std::snprintf(ob, sizeof(ob), "%03u", (unsigned)net.targetIp[k]);
        drawTextCentered(sysFB, ox + 48, 213, ob, sel ? colGoldHi : colCream, 2);
      }

      drawBoxBorder(sysFB, 250, 244, 100, 32, colPanelHi, colGold, 242);
      drawTextCentered(sysFB, 300, 252, "-10 (L)", colCream, 2);
      drawBoxBorder(sysFB, 360, 244, 100, 32, colPanelHi, colGold, 242);
      drawTextCentered(sysFB, 410, 252, "-1", colCream, 2);
      drawBoxBorder(sysFB, 496, 244, 100, 32, colPanelHi, colGold, 242);
      drawTextCentered(sysFB, 546, 252, "+1", colCream, 2);
      drawBoxBorder(sysFB, 606, 244, 100, 32, colPanelHi, colGold, 242);
      drawTextCentered(sysFB, 656, 252, "+10 (R)", colCream, 2);

      drawBoxBorder(sysFB, 190, 288, 182, 40, rgba(42, 92, 46), colGoldHi, 248);
      drawVitaButtonIcon(sysFB, 198, 299, 'X', colGoldHi);
      drawText(sysFB, 222, 300, "HOST 19450", colCream, 2);

      drawBoxBorder(sysFB, 378, 288, 182, 40, rgba(36, 72, 118), colGoldHi, 248);
      drawVitaButtonIcon(sysFB, 386, 299, 'T', colGoldHi);
      drawText(sysFB, 410, 300, "TCP 19450", colCream, 2);

      drawBoxBorder(sysFB, 566, 288, 204, 40, rgba(96, 56, 28), colGoldHi, 248);
      drawTextCentered(sysFB, 668, 300, "WEB HTTP :3000", colGoldHi, 2);

      drawBoxBorder(sysFB, 190, 338, 580, 36,
                    net.aiBotEnabled ? rgba(92, 62, 22) : colPanelHi,
                    net.aiBotEnabled ? colGoldHi : colGold, 246);
      drawVitaButtonIcon(sysFB, 202, 347, 'S', colGoldHi);
      drawText(sysFB, 228, 348,
               net.aiBotEnabled ? "IA RIVAL / BOT: ACTIVO (CIUDADES Y CUARTELES)" : "ACTIVAR IA RIVAL / BOT (MODO PELEAS)",
               colCream, 2);

      drawBoxBorder(sysFB, 190, 384, 284, 38, colPanelHi, colCrimson, 246);
      drawTextCentered(sysFB, 332, 395, "DESCONECTAR", rgba(255, 166, 156), 2);

      drawBoxBorder(sysFB, 486, 384, 284, 38, colPanelHi, colGold, 246);
      drawVitaButtonIcon(sysFB, 498, 394, 'O', colGold);
      drawText(sysFB, 526, 395, "VOLVER", colCream, 2);

      // Connected cross-platform peers strip
      char peersBuf[96];
      int cnt = net.activePeerCount();
      if (cnt == 0) {
        std::snprintf(peersBuf, sizeof(peersBuf), "CONECTADOS: SOLO TU (VITA)  |  TCP 19450 = VITA/3DS/WIIU/PC  |  HTTP 3000 = WEB");
      } else {
        int off = std::snprintf(peersBuf, sizeof(peersBuf), "ALIADOS (%d): ", cnt);
        for (int p = 0; p < VitaNetManager::MAX_PEERS && off < 78; ++p) {
          if (net.peers[p].active) {
            off += std::snprintf(peersBuf + off, sizeof(peersBuf) - off, "[%s]%s ",
                                 VitaNetManager::platformTag(net.peers[p].platform), net.peers[p].name);
          }
        }
      }
      drawTextCentered(sysFB, SCREEN_W / 2, 438, peersBuf, colCream, 1);
      drawTextCentered(sysFB, SCREEN_W / 2, 464, "PARA JUGAR CON WEB: PON IP DEL PC Y MISMO CODIGO DE SALA", colGold, 2);
    } else if (!photoMode) {
      // Top Left Status Bar
      drawMedievalPanel(sysFB, 8, 6, 860, 42, colPanel, colGold, colGoldDim, 232);
      ColorRGB bc = getPlayerBannerColor(playerColor);
      drawRect(sysFB, 16, 13, 20, 28, rgba(bc.r, bc.g, bc.b));
      drawCrownIcon(sysFB, 40, 15, colGoldHi, rgba(bc.r, bc.g, bc.b));

      char statusBuf[64];
      int shownHp = net.isRealMultiplayer() ? std::min(world.kingHp, net.pvpHp) : world.kingHp;
      if (world.gameMode == MODE_COMBAT) {
        std::snprintf(statusBuf, sizeof(statusBuf), "C:%d HP:%d B:%d %dFPS",
                      (int)world.cities.size(), shownHp, world.kingKills, currentFps);
      } else {
        std::snprintf(statusBuf, sizeof(statusBuf), "C:%d A:%d %dFPS PAZ",
                      (int)world.cities.size(), (int)world.villagers.size(), currentFps);
      }
      drawText(sysFB, 62, 20, statusBuf, world.gameMode == MODE_COMBAT ? rgba(255, 208, 192) : colCream, 2);

      if (rearHudFlash) {
        drawBoxBorder(sysFB, 356, 12, 80, 30, rgba(36, 74, 118), rgba(146, 212, 255), 245);
        drawText(sysFB, 364, 20, "TACTIL", rgba(224, 244, 255), 2);
      }

      // Top Action Pills (Touch + Indicator)
      bool netActive = net.connected || net.aiBotEnabled || (net.role != VitaNetManager::ROLE_OFFLINE);
      drawBoxBorder(sysFB, 442, 12, 82, 30, netActive ? rgba(44, 102, 48) : colPanelHi,
                    netActive ? colGoldHi : colGold, 245);
      drawTextCentered(sysFB, 483, 20, net.connected ? "ONLINE" : (net.aiBotEnabled ? "BOT IA" : "SALA"), colCream, 2);

      drawBoxBorder(sysFB, 530, 12, 88, 30, resDiv == 2 ? rgba(52, 92, 42) : colPanelHi, colGold, 245);
      drawTextCentered(sysFB, 574, 20, resDiv == 2 ? "30FPS" : "HD 30", colGoldHi, 2);

      drawBoxBorder(sysFB, 624, 12, 84, 30, kingMode ? rgba(118, 48, 24) : colPanelHi, colGold, 245);
      drawTextCentered(sysFB, 666, 20, kingMode ? "REY" : "OBRA", colGoldHi, 2);

      if (kingMode) {
        drawBoxBorder(sysFB, 714, 12, 82, 30, horseMounted ? rgba(102, 66, 28) : colPanelHi, colGold, 245);
        drawTextCentered(sysFB, 755, 20, horseMounted ? "JINETE" : "A PIE", colCream, 2);
      } else {
        drawBoxBorder(sysFB, 714, 12, 82, 30, demolishMode ? colCrimson : colPanelHi,
                      demolishMode ? rgba(255, 146, 136) : colGold, 245);
        drawDemolishIcon(sysFB, 718, 16, demolishMode ? colCream : colCrimson);
        drawText(sysFB, 740, 20, "DEL", demolishMode ? colCream : rgba(244, 178, 164), 2);
      }

      drawBoxBorder(sysFB, 802, 12, 62, 30, colPanelHi, colGold, 245);
      drawTextCentered(sysFB, 833, 20, "MENU", colGoldHi, 2);

      // Top-Right Live Minimap (76x76)
      int mmX = SCREEN_W - MINIMAP_SZ - 12;
      int mmY = 6;
      drawBoxBorder(sysFB, mmX - 3, mmY - 3, MINIMAP_SZ + 6, MINIMAP_SZ + 6, colPanel, colGold, 255);
      for (int y = 0; y < MINIMAP_SZ; ++y) {
        std::memcpy(sysFB + (mmY + y) * SCREEN_W + mmX, minimapCache + y * MINIMAP_SZ, MINIMAP_SZ * sizeof(uint32_t));
      }
      // Cities, Ally & Cursor/King dot on Minimap
      for (const auto& c : world.cities) {
        int cx = mmX + (c.gx * MINIMAP_SZ) / WORLD_SIZE;
        int cz = mmY + (c.gz * MINIMAP_SZ) / WORLD_SIZE;
        drawRect(sysFB, cx - 2, cz - 2, 5, 5, colGoldHi);
      }
      for (int p = 0; p < VitaNetManager::MAX_PEERS; ++p) {
        if (!net.peers[p].active) continue;
        int px = mmX + ((int)net.peers[p].x * MINIMAP_SZ) / WORLD_SIZE;
        int pz = mmY + ((int)net.peers[p].z * MINIMAP_SZ) / WORLD_SIZE;
        ColorRGB pc = getPlayerBannerColor(net.peers[p].colorIdx);
        drawRect(sysFB, px - 2, pz - 2, 4, 4, rgba(pc.r, pc.g, pc.b));
      }
      int curMx = mmX + (cursorGx * MINIMAP_SZ) / WORLD_SIZE;
      int curMz = mmY + (cursorGz * MINIMAP_SZ) / WORLD_SIZE;
      drawRect(sysFB, curMx - 2, curMz - 2, 4, 4, rgba(255, 255, 255));

      if (kingMode) {
        drawMedievalPanel(sysFB, 10, 470, SCREEN_W - 20, 66, colPanel, colGold, colGoldDim, 236);
        drawCrownIcon(sysFB, 22, 480, colGoldHi, rgba(bc.r, bc.g, bc.b));
        drawText(sysFB, 48, 482,
                 world.gameMode == MODE_COMBAT
                   ? "MODO REY: X ESPADA | SELECT CABALLO | L GALOPE | START OBRA"
                   : "MODO REY: STICK MOVER | SELECT CABALLO | L GALOPE | START OBRA",
                 colGoldHi, 2);
        if (!world.cities.empty()) {
          const City& c = world.cities[activeCityIdx % world.cities.size()];
          int dist = (int)std::hypot((float)c.gx - kingX, (float)c.gz - kingZ);
          char cBuf[128];
          if (world.gameMode == MODE_COMBAT) {
            std::snprintf(cBuf, sizeof(cBuf), "HP %d/%d | BAJAS %d | BRUJULA: %s (%d M)",
                          world.kingHp, world.kingMaxHp, world.kingKills, c.name, dist);
          } else {
            std::snprintf(cBuf, sizeof(cBuf), "BRUJULA: %s (%d M)  |  DPAD IZQ/DER: VIAJAR A CIUDADES", c.name, dist);
          }
          drawText(sysFB, 24, 508, cBuf, colCream, 2);
        } else {
          char cBuf[96];
          if (world.gameMode == MODE_COMBAT) {
            std::snprintf(cBuf, sizeof(cBuf), "VIDA REY: %d/%d  |  BAJAS: %d  |  TROPAS: %d",
                          world.kingHp, world.kingMaxHp, world.kingKills, (int)world.soldiers.size());
          } else {
            std::snprintf(cBuf, sizeof(cBuf), "AUN NO HAY CIUDADES (USA CENTRO URBANO EN MODO OBRA)");
          }
          drawText(sysFB, 24, 508, cBuf, rgba(212, 196, 160), 2);
        }
        drawBoxBorder(sysFB, 782, 478, 158, 50, rgba(132, 36, 32), colGoldHi, 248);
        drawVitaButtonIcon(sysFB, 792, 494, 'X', colGoldHi);
        drawText(sysFB, 818, 495, "ESPADA", colGoldHi, 2);
      } else if (net.pvpAliveState == 1 && net.isRealMultiplayer() && !net.pvpMatchEnded) {
        int sec = std::max(1, (int)std::ceil(net.pvpRespawnSec));
        int tcs = world.countTownCentersFor(net.localSlot, playerColor, true);
        drawMedievalPanel(sysFB, 210, 446, 540, 76, rgba(92, 24, 24), colGoldHi, colCrimson, 244);
        char rb[64];
        std::snprintf(rb, sizeof(rb), "HAS CAIDO - REAPARECIENDO EN %d S", sec);
        drawTextCentered(sysFB, SCREEN_W / 2, 460, rb, colGoldHi, 2);
        char rsub[64];
        std::snprintf(rsub, sizeof(rsub), "CENTROS URBANOS RESTANTES: %d", tcs);
        drawTextCentered(sysFB, SCREEN_W / 2, 490, rsub, colCream, 2);
      } else if (net.pvpAliveState == 2 && !net.pvpMatchEnded) {
        drawMedievalPanel(sysFB, 190, 452, 580, 68, rgba(36, 22, 48), colGold, colGoldDim, 242);
        drawTextCentered(sysFB, SCREEN_W / 2, 464, "MODO ESPECTADOR - SIN CENTROS URBANOS", colGoldHi, 2);
        char sb[64];
        std::snprintf(sb, sizeof(sb), "ESPERANDO FIN DE LA PARTIDA (VIVOS: %d)", net.pvpSurvivors);
        drawTextCentered(sysFB, SCREEN_W / 2, 492, sb, colCream, 2);
      } else {
        // Category Tabs + Selected Tool Name + Action Buttons (y=428..460)
        static const char* kCatNames[4] = {"TERRENO", "EDIFIC.", "DEFENSA", "NATURA"};
        for (int c = 0; c < 4; ++c) {
          int tx = 10 + c * 116;
          bool active = (activeCat == (ToolCategory)c);
          drawBoxBorder(sysFB, tx, 428, 110, 32, active ? rgba(118, 72, 26) : colPanel,
                        active ? colGoldHi : colGold, 242);
          drawTextCentered(sysFB, tx + 55, 437, kCatNames[c], active ? colGoldHi : colCream, 2);
        }

        // Current selected tool full name pill
        drawBoxBorder(sysFB, 478, 428, 234, 32, colPanel, colGoldDim, 235);
        drawTextCentered(sysFB, 595, 437, demolishMode ? "DEMOLER OBJETO" : kTools[selectedTool].name,
                         demolishMode ? rgba(255, 160, 150) : colGoldHi, 2);

        // Quick Touch Place [X] & Rotate [T] buttons
        drawBoxBorder(sysFB, 718, 428, 110, 32, rgba(46, 98, 46), colGoldHi, 246);
        drawVitaButtonIcon(sysFB, 724, 435, 'X', colGoldHi);
        drawText(sysFB, 746, 437, "PONER", colCream, 2);

        char rotBuf[16];
        std::snprintf(rotBuf, sizeof(rotBuf), "%d*", (int)buildRot * 90);
        drawBoxBorder(sysFB, 834, 428, 116, 32, colPanelHi, colGold, 246);
        drawVitaButtonIcon(sysFB, 840, 435, 'T', colGoldHi);
        drawText(sysFB, 864, 437, rotBuf, colGoldHi, 2);

        // Bottom Catalog Dock with 26x26 Pixel-Art Medieval Icons + Large Labels!
        drawMedievalPanel(sysFB, 6, 464, SCREEN_W - 12, 74, colPanel, colGold, colGoldDim, 240);
        for (size_t i = 0; i < catTools.size(); ++i) {
          ToolId tid = catTools[i];
          int sx = 12 + (int)i * 117;
          bool sel = (!demolishMode && selectedTool == tid);
          drawBoxBorder(sysFB, sx, 469, 112, 64, sel ? rgba(122, 76, 28) : colPanelHi,
                        sel ? colGoldHi : colGoldDim, 248);
          drawToolIcon(sysFB, sx + 43, 474, tid, playerColor);
          drawTextCentered(sysFB, sx + 56, 511, kTools[tid].shortCode, sel ? colGoldHi : colCream, 2);
        }
      }
    }

    if (screen == STATE_PLAYING && net.pvpMatchEnded) {
      drawMedievalPanel(sysFB, 220, 148, 520, 224, colPanel,
                        net.pvpYouWon ? colGoldHi : colCrimson, colGoldDim, 248);
      drawCrownIcon(sysFB, 470, 162, net.pvpYouWon ? colGoldHi : colCrimson, colGold);
      drawTextCentered(sysFB, SCREEN_W / 2, 194,
                       net.pvpYouWon ? "!HAS GANADO!" : "HAS PERDIDO",
                       net.pvpYouWon ? colGoldHi : rgba(255, 162, 150), 4);
      char winLine[64];
      std::snprintf(winLine, sizeof(winLine), "GANADOR: %s  (%d JUGADORES)",
                    net.pvpWinnerName[0] ? net.pvpWinnerName : "REY", net.pvpTotalPlayers);
      drawTextCentered(sysFB, SCREEN_W / 2, 246, winLine, colCream, 2);
      drawTextCentered(sysFB, SCREEN_W / 2, 276,
                       net.pvpYouWon ? "ERES EL ULTIMO REY EN PIE DEL REINO" : "TU REINO HA SIDO DERROTADO",
                       rgba(218, 202, 168), 2);

      drawBoxBorder(sysFB, 256, 312, 214, 42, rgba(42, 92, 46), colGoldHi, 250);
      drawVitaButtonIcon(sysFB, 268, 324, 'X', colGoldHi);
      drawText(sysFB, 298, 325, "REVANCHA", colCream, 2);

      drawBoxBorder(sysFB, 490, 312, 214, 42, rgba(110, 34, 30), colGoldHi, 250);
      drawVitaButtonIcon(sysFB, 502, 324, 'O', colGoldHi);
      drawText(sysFB, 532, 325, "SALIR SALA", colCream, 2);
    }

    if (toastTimer > 0.0f && toastMsg[0] != '\0' && !photoMode) {
      int tw = measureTextWidth(toastMsg, 2) + 32;
      int tx = (SCREEN_W - tw) / 2;
      drawMedievalPanel(sysFB, tx, 56, tw, 32, rgba(22, 16, 10), colGoldHi, colGold, 244);
      drawTextCentered(sysFB, SCREEN_W / 2, 65, toastMsg, colGoldHi, 2);
    }

    // Sequential burst copy cached sysFB -> CDRAM framebuffer, then flip!
    uint32_t* cdramOut = cdramPtrs[fbIdx];
    std::memcpy(cdramOut, sysFB, FB_BYTES_SINGLE);

    SceDisplayFrameBuf frameBuf{};
    frameBuf.size = sizeof(frameBuf);
    frameBuf.base = cdramOut;
    frameBuf.pitch = DISPLAY_STRIDE;
    frameBuf.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    frameBuf.width = SCREEN_W;
    frameBuf.height = SCREEN_H;
    sceDisplaySetFrameBuf(&frameBuf, SCE_DISPLAY_SETBUF_NEXTFRAME);
    // Pace the whole frame to two display refreshes (30 FPS on the Vita's 60 Hz screen).
    // Rendering time is included in this interval, avoiding an extra full-frame wait.
    while ((sceDisplayGetVcount() - frameStartVcount) < 2) {
      sceDisplayWaitVblankStart();
    }
    fbIdx ^= 1;
  }

  net.shutdown();
  audio.stop();
  sceKernelFreeMemBlock(fbMemId);
  sceKernelExitProcess(0);
  return 0;
}
