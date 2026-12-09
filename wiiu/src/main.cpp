#include <whb/proc.h>
#include <whb/sdcard.h>
#include <coreinit/screen.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/cache.h>
#include <coreinit/time.h>
#include <vpad/input.h>
#include <sndcore2/core.h>
#include <sndcore2/voice.h>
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

// Render internally at crisp 427x240 and scale 2x onto DRC (854x480) and 3x onto TV (1280x720)
constexpr int REN_W = 427;
constexpr int REN_H = 240;
constexpr int MINIMAP_SZ = 64;

constexpr uint32_t SAVE_MAGIC = 0x52444255U; // "RDBU"
constexpr uint32_t SAVE_VER = 1;

struct SaveHeaderWiiU {
  uint32_t magic;
  uint32_t version;
  uint32_t seed;
  uint32_t cityCount;
  float kingX;
  float kingZ;
  uint8_t playerColor;
  uint8_t reserved[3];
};

bool getSavePath(char* outPath, size_t maxLen, bool createDirs) {
  const char* sdRoot = WHBGetSdCardMountPath();
  if (!sdRoot || sdRoot[0] == '\0') return false;
  if (createDirs) {
    char d1[256], d2[256];
    std::snprintf(d1, sizeof(d1), "%s/wiiu", sdRoot);
    std::snprintf(d2, sizeof(d2), "%s/wiiu/ReinoDeBolsillo", sdRoot);
    mkdir(d1, 0777);
    mkdir(d2, 0777);
  }
  std::snprintf(outPath, maxLen, "%s/wiiu/ReinoDeBolsillo/reino.bin", sdRoot);
  return true;
}

bool saveWorldWiiU(const KingdomWorld& w, float kingX, float kingZ, uint8_t pColor) {
  char path[256];
  if (!getSavePath(path, sizeof(path), true)) return false;
  FILE* f = std::fopen(path, "wb");
  if (!f) return false;

  SaveHeaderWiiU hdr{};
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

bool loadWorldWiiU(KingdomWorld& w, float& kingX, float& kingZ, uint8_t& pColor) {
  char path[256];
  if (!getSavePath(path, sizeof(path), false)) return false;
  FILE* f = std::fopen(path, "rb");
  if (!f) return false;

  SaveHeaderWiiU hdr{};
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

void rebuildMinimapWiiU(const KingdomWorld& w, uint32_t* outPixels) {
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

// Convert internal 0xAABBGGRR register pixel to Wii U OSScreen 0xRRGGBBAA pixel
inline uint32_t toWiiURgba(uint32_t c) {
  uint32_t r = c & 0xFFU;
  uint32_t g = (c >> 8) & 0xFFU;
  uint32_t b = (c >> 16) & 0xFFU;
  return (r << 24) | (g << 16) | (b << 8) | 0xFFU;
}

// Wii U sndcore2 double-buffered PCM16 D-Dorian audio
struct AudioWiiU {
  static constexpr int SAMPLE_RATE = 32000;
  static constexpr int HALF_SAMPLES = 1024;
  static constexpr int TOTAL_SAMPLES = HALF_SAMPLES * 2;

  AudioSynthCore synth;
  bool active = false;
  AXVoice* voiceL = nullptr;
  AXVoice* voiceR = nullptr;
  int16_t* pcmL = nullptr;
  int16_t* pcmR = nullptr;
  int16_t tempStereo[HALF_SAMPLES * 2]{};
  int lastHalfFilled = 1;

  void init() {
    synth.init(SAMPLE_RATE);
    AXInit();

    pcmL = (int16_t*)MEMAllocFromDefaultHeapEx(TOTAL_SAMPLES * sizeof(int16_t), 0x40);
    pcmR = (int16_t*)MEMAllocFromDefaultHeapEx(TOTAL_SAMPLES * sizeof(int16_t), 0x40);
    if (!pcmL || !pcmR) return;
    std::memset(pcmL, 0, TOTAL_SAMPLES * sizeof(int16_t));
    std::memset(pcmR, 0, TOTAL_SAMPLES * sizeof(int16_t));
    DCFlushRange(pcmL, TOTAL_SAMPLES * sizeof(int16_t));
    DCFlushRange(pcmR, TOTAL_SAMPLES * sizeof(int16_t));

    voiceL = AXAcquireVoice(31, nullptr, 0);
    voiceR = AXAcquireVoice(31, nullptr, 0);
    if (!voiceL || !voiceR) return;

    auto configVoice = [&](AXVoice* v, int16_t* buf, bool isRight) {
      AXSetVoiceType(v, 0);
      AXVoiceVeData ve{0x8000, 0};
      AXSetVoiceVe(v, &ve);

      AXVoiceDeviceMixData mix[6]{};
      mix[isRight ? 1 : 0].bus[0].volume = 0x8000;
      AXSetVoiceDeviceMix(v, AX_DEVICE_TYPE_TV, 0, mix);
      AXSetVoiceDeviceMix(v, AX_DEVICE_TYPE_DRC, 0, mix);

      AXVoiceOffsets off{};
      off.dataType = AX_VOICE_FORMAT_LPCM16;
      off.loopingEnabled = AX_VOICE_LOOP_ENABLED;
      off.loopOffset = 0;
      off.endOffset = TOTAL_SAMPLES - 1;
      off.currentOffset = 0;
      off.data = buf;
      AXSetVoiceOffsets(v, &off);

      AXSetVoiceSrcType(v, AX_VOICE_SRC_TYPE_LINEAR);
      AXSetVoiceSrcRatio(v, (float)SAMPLE_RATE / 48000.0f);
      AXSetVoiceState(v, AX_VOICE_STATE_PLAYING);
    };

    configVoice(voiceL, pcmL, false);
    configVoice(voiceR, pcmR, true);
    active = true;
  }

  void pump() {
    if (!active || !voiceL) return;
    AXVoiceOffsets cur{};
    AXGetVoiceOffsets(voiceL, &cur);
    int curHalf = (cur.currentOffset >= (uint32_t)HALF_SAMPLES) ? 1 : 0;
    if (curHalf == lastHalfFilled) {
      int fillHalf = curHalf ^ 1;
      int base = fillHalf * HALF_SAMPLES;
      synth.renderStereoPCM16(tempStereo, HALF_SAMPLES);
      for (int i = 0; i < HALF_SAMPLES; ++i) {
        pcmL[base + i] = tempStereo[i * 2];
        pcmR[base + i] = tempStereo[i * 2 + 1];
      }
      DCFlushRange(pcmL + base, HALF_SAMPLES * sizeof(int16_t));
      DCFlushRange(pcmR + base, HALF_SAMPLES * sizeof(int16_t));
      lastHalfFilled = fillHalf;
    }
  }

  void shutdown() {
    if (voiceL) { AXFreeVoice(voiceL); voiceL = nullptr; }
    if (voiceR) { AXFreeVoice(voiceR); voiceR = nullptr; }
    AXQuit();
    if (pcmL) { MEMFreeToDefaultHeap(pcmL); pcmL = nullptr; }
    if (pcmR) { MEMFreeToDefaultHeap(pcmR); pcmR = nullptr; }
    active = false;
  }
};

} // namespace

int main(int argc, char** argv) {
  (void)argc; (void)argv;
  WHBProcInit();
  WHBMountSdCard();
  VPADInit();

  OSScreenInit();
  size_t tvBufSize  = OSScreenGetBufferSizeEx(SCREEN_TV);
  size_t drcBufSize = OSScreenGetBufferSizeEx(SCREEN_DRC);
  void* tvBuf  = MEMAllocFromDefaultHeapEx(tvBufSize, 0x100);
  void* drcBuf = MEMAllocFromDefaultHeapEx(drcBufSize, 0x100);
  OSScreenSetBufferEx(SCREEN_TV, tvBuf);
  OSScreenSetBufferEx(SCREEN_DRC, drcBuf);
  OSScreenEnableEx(SCREEN_TV, TRUE);
  OSScreenEnableEx(SCREEN_DRC, TRUE);

  static uint32_t renderFB[REN_W * REN_H];
  static uint32_t turboFB[(REN_W / 2) * (REN_H / 2)];
  static uint16_t zBuffer[REN_W * REN_H];
  static uint32_t minimapCache[MINIMAP_SZ * MINIMAP_SZ];

  static KingdomWorld world;
  static Renderer3D renderer;
  static AudioWiiU audio;
  static CrossplayNetManager net;

  renderer.init(zBuffer);
  world.generateNaturalWorld(4219U);
  rebuildMinimapWiiU(world, minimapCache);
  audio.init();
  net.setDefaultIdentity();

  bool modeSelectOverlay = true;
  bool netOverlay = false;
  int netSelOctet = 3;

  bool kingMode = false;
  bool horseMounted = false;
  bool demolishMode = false;
  int resDiv = 1;
  uint8_t playerColor = 0;
  uint8_t buildRot = 0;
  ToolCategory activeCat = CAT_EDIFICIOS;
  ToolId selectedTool = TOOL_TOWN_CENTER;

  float camX = 192.0f, camZ = 192.0f;
  float camYaw = 0.72f, camPitch = 0.76f, camZoom = 13.0f;
  float kingX = 192.0f, kingZ = 192.0f, kingYaw = 0.0f, kingMovePhase = 0.0f;
  float hoofTimer = 0.0f;
  int lastPaintGx = -1, lastPaintGz = -1;

  char toastMsg[64] = "REINO DE BOLSILLO WII U - PULSA A PARA CONSTRUIR";
  float toastTimer = 3.0f;
  auto showToast = [&](const char* m) {
    std::snprintf(toastMsg, sizeof(toastMsg), "%s", m);
    toastTimer = 2.5f;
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
                  (net.pvpAliveState == 2 ? "MODO ESPECTADOR" : "ESPERANDO REAPARICION"));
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
      std::snprintf(buf, sizeof(buf), "CIUDAD FUNDADA: %s", world.cities.back().name);
      showToast(buf);
    } else if (selectedTool == TOOL_WATER) {
      audio.synth.triggerSfx(6);
    } else {
      audio.synth.triggerSfx(1);
    }
  };

  VPADStatus vpad{};
  VPADReadError vpadErr = VPAD_READ_SUCCESS;
  bool touchWasDown = false;

  OSTime lastTicks = OSGetTime();
  float totalTime = 0.0f;
  float fpsAccum = 0.0f;
  int fpsFrames = 0, currentFps = 60;

  while (WHBProcIsRunning()) {
    OSTime nowTicks = OSGetTime();
    float dt = (float)OSTicksToMilliseconds(nowTicks - lastTicks) * 0.001f;
    lastTicks = nowTicks;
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
    VPADRead(VPAD_CHAN_0, &vpad, 1, &vpadErr);

    uint32_t bDown = (vpadErr == VPAD_READ_SUCCESS) ? vpad.trigger : 0;
    uint32_t bHeld = (vpadErr == VPAD_READ_SUCCESS) ? vpad.hold : 0;

    float lx = (std::fabs(vpad.leftStick.x) > 0.14f) ? vpad.leftStick.x : 0.0f;
    float ly = (std::fabs(vpad.leftStick.y) > 0.14f) ? vpad.leftStick.y : 0.0f;
    float rx = (std::fabs(vpad.rightStick.x) > 0.14f) ? vpad.rightStick.x : 0.0f;
    float ry = (std::fabs(vpad.rightStick.y) > 0.14f) ? vpad.rightStick.y : 0.0f;

    if (modeSelectOverlay) {
      camYaw += dt * 0.16f;
      if (bDown & VPAD_BUTTON_LEFT) { world.setGameMode(MODE_PEACEFUL); net.aiBotEnabled = false; audio.synth.triggerSfx(3); }
      if (bDown & VPAD_BUTTON_RIGHT) { world.setGameMode(MODE_COMBAT); net.aiBotEnabled = true; net.aiRivalMode = true; audio.synth.triggerSfx(3); }
      if (bDown & VPAD_BUTTON_A) {
        if (world.gameMode == MODE_COMBAT) { net.aiBotEnabled = true; net.aiRivalMode = true; }
        modeSelectOverlay = false;
        audio.synth.triggerSfx(4);
        showToast(world.gameMode == MODE_COMBAT ? "MULTI + IA RIVAL: PON CUARTELES" : "MODO PACIFICO SOLO ACTIVO");
      } else if (bDown & VPAD_BUTTON_Y) {
        if (loadWorldWiiU(world, kingX, kingZ, playerColor)) {
          if (world.gameMode == MODE_COMBAT) world.setGameMode(MODE_PEACEFUL);
          rebuildMinimapWiiU(world, minimapCache);
          camX = kingX; camZ = kingZ;
          modeSelectOverlay = false;
          audio.synth.triggerSfx(4);
          showToast("PARTIDA SD CARGADA (SOLO PACIFICO)");
        } else {
          showToast("SIN GUARDADO PREVIO EN SD");
        }
      }
      bool tDown = (vpadErr == VPAD_READ_SUCCESS && vpad.tpNormal.touched != 0);
      if (tDown && !touchWasDown) {
        VPADTouchData tp{};
        VPADGetTPCalibratedPoint(VPAD_CHAN_0, &tp, &vpad.tpNormal);
        int tx = std::clamp((int)tp.x / 3, 0, REN_W - 1);
        int ty = std::clamp((int)tp.y / 3, 0, REN_H - 1);
        if (ty >= 62 && ty <= 152) {
          if (tx >= 48 && tx <= 208) { world.setGameMode(MODE_PEACEFUL); net.aiBotEnabled = false; audio.synth.triggerSfx(3); }
          else if (tx >= 219 && tx <= 379) { world.setGameMode(MODE_COMBAT); net.aiBotEnabled = true; net.aiRivalMode = true; audio.synth.triggerSfx(3); }
        } else if (ty >= 164 && ty <= 202) {
          if (tx >= 48 && tx <= 252) {
            if (world.gameMode == MODE_COMBAT) { net.aiBotEnabled = true; net.aiRivalMode = true; }
            modeSelectOverlay = false;
            audio.synth.triggerSfx(4);
            showToast(world.gameMode == MODE_COMBAT ? "MULTI + IA RIVAL: PON CUARTELES" : "MODO PACIFICO SOLO ACTIVO");
          } else if (tx >= 260 && tx <= 379) {
            if (loadWorldWiiU(world, kingX, kingZ, playerColor)) {
              if (world.gameMode == MODE_COMBAT) world.setGameMode(MODE_PEACEFUL);
              rebuildMinimapWiiU(world, minimapCache);
              camX = kingX; camZ = kingZ;
              modeSelectOverlay = false;
              audio.synth.triggerSfx(4);
              showToast("PARTIDA SD CARGADA (SOLO PACIFICO)");
            } else {
              showToast("SIN GUARDADO PREVIO EN SD");
            }
          }
        }
      }
      touchWasDown = tDown;
    } else {
    camYaw -= rx * 2.1f * dt;
    camPitch = std::clamp(camPitch - ry * 1.4f * dt, 0.44f, 1.30f);

    if (bHeld & VPAD_BUTTON_ZL) camZoom = std::min(22.0f, camZoom + 10.0f * dt);
    if (bHeld & VPAD_BUTTON_ZR) camZoom = std::max(6.0f, camZoom - 10.0f * dt);

    if (net.pvpMatchEnded && !netOverlay) {
      if (bDown & VPAD_BUTTON_A) {
        net.sendRematch(world, playerColor);
        audio.synth.triggerSfx(4);
        showToast("INICIANDO REVANCHA...");
      } else if (bDown & VPAD_BUTTON_B) {
        net.disconnect();
        net.aiBotEnabled = false;
        world.setGameMode(MODE_PEACEFUL);
        audio.synth.triggerSfx(3);
        showToast("SALISTE DE LA SALA");
      }
    }

    if (bDown & VPAD_BUTTON_Y) {
      if (net.pvpAliveState != 0 || net.pvpMatchEnded) {
        kingMode = false;
        horseMounted = false;
        showToast(net.pvpMatchEnded ? "PARTIDA TERMINADA" :
                  (net.pvpAliveState == 2 ? "MODO ESPECTADOR" : "ESPERANDO REAPARICION"));
      } else {
        kingMode = !kingMode;
        if (kingMode) {
          kingX = camX; kingZ = camZ;
          showToast("MODO REY ACTIVO (MINUS: CABALLO)");
        } else {
          horseMounted = false;
          showToast("MODO ARQUITECTO");
        }
        audio.synth.triggerSfx(3);
      }
    }

    if (bDown & VPAD_BUTTON_MINUS) {
      if (kingMode && net.pvpAliveState == 0 && !net.pvpMatchEnded) {
        horseMounted = !horseMounted;
        audio.synth.triggerSfx(5);
        showToast(horseMounted ? "MONTADO EN CABALLO REAL" : "DESMONTADO A PIE");
      } else {
        playerColor = (uint8_t)((playerColor + 1) % 6);
        audio.synth.triggerSfx(3);
      }
    }

    if (bDown & VPAD_BUTTON_PLUS) {
      if (bHeld & VPAD_BUTTON_ZL) {
        net.initSystemNet();
        netOverlay = !netOverlay;
        audio.synth.triggerSfx(3);
      } else {
        if (saveWorldWiiU(world, kingX, kingZ, playerColor)) showToast("REINO GUARDADO EN SD");
        else showToast("NO HAY TARJETA SD");
        audio.synth.triggerSfx(4);
      }
    }

    if (netOverlay && (bDown & VPAD_BUTTON_B)) {
      netOverlay = false;
      audio.synth.triggerSfx(3);
    } else if ((bDown & VPAD_BUTTON_B) && !kingMode && !net.pvpMatchEnded && net.pvpAliveState == 0) {
      demolishMode = !demolishMode;
      audio.synth.triggerSfx(3);
    }
    if ((bDown & VPAD_BUTTON_X) && netOverlay && !net.pvpMatchEnded && net.pvpAliveState == 0) {
      GameMode nxt = (world.gameMode == MODE_COMBAT) ? MODE_PEACEFUL : MODE_COMBAT;
      world.setGameMode(nxt);
      net.sendGameMode(nxt);
      audio.synth.triggerSfx(4);
      showToast(nxt == MODE_COMBAT ? "MODO SALA: PELEAS" : "MODO SALA: PACIFICO");
    } else if ((bDown & VPAD_BUTTON_X) && !kingMode && !netOverlay && !net.pvpMatchEnded && net.pvpAliveState == 0) {
      buildRot = (uint8_t)((buildRot + 1) & 3);
      audio.synth.triggerSfx(3);
    }

    if (!kingMode && !netOverlay) {
      if ((bDown & VPAD_BUTTON_UP) || (bDown & VPAD_BUTTON_DOWN)) {
        int d = (bDown & VPAD_BUTTON_DOWN) ? 1 : -1;
        activeCat = (ToolCategory)(((int)activeCat + d + 4) % 4);
        refreshCatTools();
        selectedTool = catTools[0];
        demolishMode = false;
        audio.synth.triggerSfx(3);
      }
      if ((bDown & VPAD_BUTTON_LEFT) || (bDown & VPAD_BUTTON_RIGHT) ||
          (bDown & VPAD_BUTTON_L)    || (bDown & VPAD_BUTTON_R)) {
        int d = ((bDown & VPAD_BUTTON_RIGHT) || (bDown & VPAD_BUTTON_R)) ? 1 : -1;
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

    if (kingMode && !netOverlay) {
      float mx = rightX * lx + fwdX * ly;
      float mz = rightZ * lx + fwdZ * ly;
      float mag = std::hypot(mx, mz);
      if (mag > 0.05f) {
        mx /= mag; mz /= mag;
        bool gallop = horseMounted && ((bHeld & VPAD_BUTTON_L) != 0);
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
    } else if (!netOverlay) {
      float panSp = (7.2f + camZoom * 0.35f) * dt;
      camX += (rightX * lx + fwdX * ly) * panSp;
      camZ += (rightZ * lx + fwdZ * ly) * panSp;
    }
    camX = std::clamp(camX, 2.0f, (float)(WORLD_SIZE - 3));
    camZ = std::clamp(camZ, 2.0f, (float)(WORLD_SIZE - 3));

    if (!net.pvpMatchEnded && net.pvpAliveState == 0) {
      if (!kingMode && !netOverlay) {
        int cursorGx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
        int cursorGz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);
        if (bDown & VPAD_BUTTON_A) {
          lastPaintGx = -1; lastPaintGz = -1;
          placeAt(cursorGx, cursorGz, false);
        } else if ((bHeld & VPAD_BUTTON_A) && (selectedTool <= TOOL_ELEV_DOWN || demolishMode)) {
          placeAt(cursorGx, cursorGz, true);
        }
      } else if (kingMode && !netOverlay && (bDown & VPAD_BUTTON_A)) {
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

    // Wii U GamePad Touchscreen (mapped to REN_W x REN_H = 427x240)
    bool touchDown = (vpadErr == VPAD_READ_SUCCESS && vpad.tpNormal.touched != 0);
    if (touchDown && !touchWasDown) {
      VPADTouchData tp{};
      VPADGetTPCalibratedPoint(VPAD_CHAN_0, &tp, &vpad.tpNormal);
      int tx = std::clamp((int)tp.x / 3, 0, REN_W - 1);
      int ty = std::clamp((int)tp.y / 3, 0, REN_H - 1);

      if (netOverlay) {
        // Crossplay Lobby panel bounds: x: 24..403, y: 16..224
        if (ty >= 20 && ty <= 40 && tx >= 332 && tx <= 398) {
          netOverlay = false;
          audio.synth.triggerSfx(3);
        } else if (ty >= 64 && ty <= 86) {
          if (tx >= 32 && tx <= 60) { net.cycleRoomPreset(-1); audio.synth.triggerSfx(3); }
          else if (tx >= 270 && tx <= 298) { net.cycleRoomPreset(1); audio.synth.triggerSfx(3); }
          else if (tx >= 306 && tx <= 396) {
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
              int cx = 148 + c * 30;
              if (tx >= cx && tx <= cx + 26) { net.adjustRoomSuffixChar(c, 1); audio.synth.triggerSfx(3); }
            }
          }
        } else if (ty >= 94 && ty <= 118) {
          for (int k = 0; k < 4; ++k) {
            int ox = 32 + k * 60;
            if (tx >= ox && tx <= ox + 54) { netSelOctet = k; audio.synth.triggerSfx(3); }
          }
        } else if (ty >= 122 && ty <= 146) {
          if (tx >= 32 && tx <= 88) { net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 246) & 255); audio.synth.triggerSfx(3); }
          else if (tx >= 92 && tx <= 148) { net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 255) & 255); audio.synth.triggerSfx(3); }
          else if (tx >= 152 && tx <= 208) { net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 1) & 255); audio.synth.triggerSfx(3); }
          else if (tx >= 212 && tx <= 268) { net.targetIp[netSelOctet] = (uint8_t)((net.targetIp[netSelOctet] + 10) & 255); audio.synth.triggerSfx(3); }
          else if (tx >= 278 && tx <= 396) {
            net.disconnect();
            net.aiBotEnabled = false;
            if (world.gameMode == MODE_COMBAT) world.setGameMode(MODE_PEACEFUL);
            showToast("DESCONECTADO (PACIFICO EN SOLO)");
          }
        } else if (ty >= 154 && ty <= 182) {
          if (tx >= 32 && tx <= 148) {
            if (net.startHostLan()) { audio.synth.triggerSfx(4); showToast("HOST WIIU ACTIVO (19450)"); }
            else showToast(net.statusMsg);
          } else if (tx >= 156 && tx <= 272) {
            if (net.startJoinTcp()) { audio.synth.triggerSfx(3); netOverlay = false; showToast(net.statusMsg); }
            else showToast(net.statusMsg);
          } else if (tx >= 280 && tx <= 396) {
            if (net.startJoinHttpServer()) { audio.synth.triggerSfx(3); netOverlay = false; showToast(net.statusMsg); }
            else showToast(net.statusMsg);
          }
        }
      } else if (net.pvpMatchEnded) {
        if (ty >= 150 && ty <= 186) {
          if (tx >= 64 && tx <= 208) {
            net.sendRematch(world, playerColor);
            audio.synth.triggerSfx(4);
            showToast("INICIANDO REVANCHA...");
          } else if (tx >= 218 && tx <= 362) {
            net.disconnect();
            net.aiBotEnabled = false;
            world.setGameMode(MODE_PEACEFUL);
            audio.synth.triggerSfx(3);
            showToast("SALISTE DE LA SALA");
          }
        } else if (ty <= 24 && tx >= 319 && tx <= 351) {
          net.initSystemNet();
          netOverlay = true;
          audio.synth.triggerSfx(3);
        }
      } else {
        if (!kingMode && tx >= 356 && tx <= 420 && ty >= 4 && ty <= 68) {
          camX = std::clamp((float)((tx - 356) * WORLD_SIZE) / (float)MINIMAP_SZ, 2.0f, (float)(WORLD_SIZE - 3));
          camZ = std::clamp((float)((ty - 4) * WORLD_SIZE) / (float)MINIMAP_SZ, 2.0f, (float)(WORLD_SIZE - 3));
          audio.synth.triggerSfx(3);
        } else if (ty <= 24) {
          if (tx >= 196 && tx <= 236) {
            if (net.pvpAliveState != 0) {
              showToast(net.pvpAliveState == 2 ? "MODO ESPECTADOR" : "ESPERANDO REAPARICION");
            } else {
              kingMode = !kingMode;
              if (kingMode) { kingX = camX; kingZ = camZ; } else horseMounted = false;
              audio.synth.triggerSfx(3);
            }
          } else if (tx >= 240 && tx <= 280) {
            if (net.pvpAliveState != 0) showToast("ACCION BLOQUEADA");
            else if (kingMode) { horseMounted = !horseMounted; audio.synth.triggerSfx(5); }
            else { demolishMode = !demolishMode; audio.synth.triggerSfx(3); }
          } else if (tx >= 284 && tx <= 316) {
            if (saveWorldWiiU(world, kingX, kingZ, playerColor)) showToast("GUARDADO SD");
            audio.synth.triggerSfx(4);
          } else if (tx >= 319 && tx <= 351) {
            net.initSystemNet();
            netOverlay = true;
            audio.synth.triggerSfx(3);
          }
        } else if (net.pvpAliveState == 0 && !kingMode && ty >= 182 && ty <= 200) {
          for (int c = 0; c < 4; ++c) {
            int x0 = 6 + c * 62;
            if (tx >= x0 && tx <= x0 + 58) {
              activeCat = (ToolCategory)c;
              refreshCatTools();
              selectedTool = catTools[0];
              demolishMode = false;
              audio.synth.triggerSfx(3);
              break;
            }
          }
          if (tx >= 324 && tx <= 420) {
            int gx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
            int gz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);
            placeAt(gx, gz, false);
          }
        } else if (net.pvpAliveState == 0 && !kingMode && ty >= 202 && ty <= 238) {
          int slot = (tx - 6) / 52;
          if (slot >= 0 && slot < (int)catTools.size()) {
            selectedTool = catTools[slot];
            demolishMode = false;
            audio.synth.triggerSfx(3);
          }
        } else if (net.pvpAliveState == 0 && kingMode && ty >= 204 && tx >= 332 && tx <= 421) {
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
        rebuildMinimapWiiU(world, minimapCache);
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
      rebuildMinimapWiiU(world, minimapCache);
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

    // ================== RENDER 3D (427x240) ==================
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
    uint32_t* target3D = (resDiv == 2) ? turboFB : renderFB;
    renderer.beginFrame(target3D, REN_W, REN_H, resDiv, eyePos, targetPos, farFog);

    int cursorGx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
    int cursorGz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);
    int visRad = std::clamp((int)(camZoom * 0.90f) + 5, 12, 16);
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

    renderer.composeToSysFB(renderFB);

    // ================== HUD OVERLAY (427x240) ==================
    UIViewport vp{renderFB, REN_W, REN_H};
    const uint32_t colPanel = rgba(24, 18, 13);
    const uint32_t colPanelHi = rgba(44, 33, 22);
    const uint32_t colGold = rgba(232, 188, 76);
    const uint32_t colGoldHi = rgba(255, 226, 128);
    const uint32_t colGoldDim = rgba(124, 92, 38);
    const uint32_t colCream = rgba(246, 234, 204);
    const uint32_t colCrimson = rgba(188, 46, 38);

    if (modeSelectOverlay) {
      drawMedievalPanelVP(vp, 34, 22, 359, 196, colPanel, colGoldHi, colGold, 244);
      drawTextCenteredVP(vp, REN_W / 2, 32, "REINO DE BOLSILLO WII U - ELIGE MODO", colGoldHi, 1);
      drawTextCenteredVP(vp, REN_W / 2, 46, "DPAD IZQ / DER O TOCA EN EL GAMEPAD", rgba(212, 196, 160), 1);

      bool isCombat = (world.gameMode == MODE_COMBAT);
      drawBoxBorderVP(vp, 48, 62, 160, 90,
                      !isCombat ? rgba(38, 86, 44) : colPanelHi,
                      !isCombat ? colGoldHi : colGoldDim, 250);
      drawTextCenteredVP(vp, 128, 78, "SOLO (PACIFICO)", !isCombat ? colGoldHi : colCream, 1);
      drawTextCenteredVP(vp, 128, 100, "CONSTRUCCION LIBRE", colCream, 1);
      drawTextCenteredVP(vp, 128, 114, "SIN COMBATE SOLO", colCream, 1);
      drawTextCenteredVP(vp, 128, 132, !isCombat ? "[ACTIVO]" : "ELEGIR", rgba(176, 234, 176), 1);

      drawBoxBorderVP(vp, 219, 62, 160, 90,
                      isCombat ? rgba(114, 34, 30) : colPanelHi,
                      isCombat ? colGoldHi : colGoldDim, 250);
      drawTextCenteredVP(vp, 299, 78, "PELEAS (MULTI+IA)", isCombat ? colGoldHi : colCream, 1);
      drawTextCenteredVP(vp, 299, 100, "CUARTELES", colCream, 1);
      drawTextCenteredVP(vp, 299, 114, "Y CIUDAD IA RIVAL", colCream, 1);
      drawTextCenteredVP(vp, 299, 132, isCombat ? "[ACTIVO]" : "ELEGIR", rgba(255, 192, 184), 1);

      drawBoxBorderVP(vp, 48, 164, 204, 36, rgba(102, 46, 24), colGoldHi, 252);
      drawTextCenteredVP(vp, 150, 178, "EMPEZAR MUNDO (A)", colGoldHi, 1);

      drawBoxBorderVP(vp, 260, 164, 119, 36, colPanelHi, colGold, 250);
      drawTextCenteredVP(vp, 319, 178, "CARGAR SD (Y)", colCream, 1);
    } else {
    int shownHp = net.isRealMultiplayer() ? std::min(world.kingHp, net.pvpHp) : world.kingHp;
    drawMedievalPanelVP(vp, 4, 4, 349, 20, colPanel, colGold, colGoldDim, 232);
    ColorRGB bc = getPlayerBannerColor(playerColor);
    drawRectVP(vp, 8, 7, 10, 14, rgba(bc.r, bc.g, bc.b));
    char hdr[64];
    if (world.gameMode == MODE_COMBAT) {
      std::snprintf(hdr, sizeof(hdr), "HP:%d K:%d C:%d %dFPS",
                    shownHp, world.kingKills, (int)world.cities.size(), currentFps);
    } else {
      std::snprintf(hdr, sizeof(hdr), "WIIU C:%d R:%d %dFPS",
                    (int)world.cities.size(),
                    net.connected ? (net.activePeerCount() + 1) : 1,
                    currentFps);
    }
    drawTextVP(vp, 22, 10, hdr, world.gameMode == MODE_COMBAT ? rgba(255, 206, 192) : colCream, 1);

    drawBoxBorderVP(vp, 196, 6, 40, 16, kingMode ? rgba(118, 48, 24) : colPanelHi, colGold, 245);
    drawTextCenteredVP(vp, 216, 10, kingMode ? "REY" : "OBRA", colGoldHi, 1);

    drawBoxBorderVP(vp, 240, 6, 40, 16, demolishMode ? colCrimson : colPanelHi, colGold, 245);
    drawTextCenteredVP(vp, 260, 10, kingMode ? (horseMounted ? "JINET" : "PIE") : "DEL", colCream, 1);

    drawBoxBorderVP(vp, 284, 6, 32, 16, rgba(46, 98, 46), colGold, 245);
    drawTextCenteredVP(vp, 300, 10, "SAVE", colCream, 1);

    bool netAct = net.connected || net.aiBotEnabled || (net.role != CrossplayNetManager::ROLE_OFFLINE);
    drawBoxBorderVP(vp, 319, 6, 32, 16, netAct ? rgba(44, 102, 48) : colPanelHi,
                    netAct ? colGoldHi : colGold, 245);
    drawTextCenteredVP(vp, 335, 10, net.connected ? "ONL" : "SALA", colGoldHi, 1);

    // Minimap (64x64 top-right)
    drawBoxBorderVP(vp, 354, 2, MINIMAP_SZ + 4, MINIMAP_SZ + 4, colPanel, colGold, 255);
    for (int y = 0; y < MINIMAP_SZ; ++y) {
      std::memcpy(renderFB + (4 + y) * REN_W + 356, minimapCache + y * MINIMAP_SZ, MINIMAP_SZ * sizeof(uint32_t));
    }
    for (const auto& c : world.cities) {
      drawRectVP(vp, 356 + (c.gx * MINIMAP_SZ) / WORLD_SIZE - 1,
                 4 + (c.gz * MINIMAP_SZ) / WORLD_SIZE - 1, 3, 3, colGoldHi);
    }
    for (int p = 0; p < CrossplayNetManager::MAX_PEERS; ++p) {
      if (!net.peers[p].active) continue;
      ColorRGB pc = getPlayerBannerColor(net.peers[p].colorIdx);
      drawRectVP(vp, 356 + ((int)net.peers[p].x * MINIMAP_SZ) / WORLD_SIZE - 1,
                 4 + ((int)net.peers[p].z * MINIMAP_SZ) / WORLD_SIZE - 1, 3, 3, rgba(pc.r, pc.g, pc.b));
    }
    drawRectVP(vp, 356 + (cursorGx * MINIMAP_SZ) / WORLD_SIZE - 1,
               4 + (cursorGz * MINIMAP_SZ) / WORLD_SIZE - 1, 3, 3, rgba(255, 255, 255));

    if (!netOverlay && net.pvpMatchEnded) {
      drawMedievalPanelVP(vp, 50, 50, 326, 144, colPanel,
                          net.pvpYouWon ? colGoldHi : colCrimson, colGoldDim, 248);
      drawTextCenteredVP(vp, REN_W / 2, 68,
                         net.pvpYouWon ? "!HAS GANADO!" : "HAS PERDIDO",
                         net.pvpYouWon ? colGoldHi : rgba(255, 162, 150), 2);
      char wStr[64];
      std::snprintf(wStr, sizeof(wStr), "GANADOR: %s (%d JUGADORES)",
                    net.pvpWinnerName[0] ? net.pvpWinnerName : "REY", net.pvpTotalPlayers);
      drawTextCenteredVP(vp, REN_W / 2, 108, wStr, colCream, 1);
      drawTextCenteredVP(vp, REN_W / 2, 126,
                         net.pvpYouWon ? "VICTORIA EN DUELO DE REYES" : "TU REINO FUE DERROTADO",
                         rgba(212, 196, 160), 1);

      drawBoxBorderVP(vp, 64, 150, 144, 34, rgba(42, 92, 46), colGoldHi, 252);
      drawTextCenteredVP(vp, 136, 163, "REVANCHA (A)", colCream, 1);

      drawBoxBorderVP(vp, 218, 150, 144, 34, rgba(110, 34, 30), colGoldHi, 252);
      drawTextCenteredVP(vp, 290, 163, "SALIR SALA (B)", colCream, 1);
    } else if (!netOverlay && net.pvpAliveState == 1 && net.isRealMultiplayer()) {
      int sec = std::max(1, (int)std::ceil(net.pvpRespawnSec));
      int tcs = world.countTownCentersFor(net.localSlot, playerColor, true);
      drawMedievalPanelVP(vp, 56, 202, 314, 34, rgba(96, 24, 24), colGoldHi, colCrimson, 244);
      char rb[64];
      std::snprintf(rb, sizeof(rb), "CAISTE - REAPARECIENDO EN %dS (CU:%d)", sec, tcs);
      drawTextCenteredVP(vp, REN_W / 2, 215, rb, colGoldHi, 1);
    } else if (!netOverlay && net.pvpAliveState == 2) {
      drawMedievalPanelVP(vp, 52, 202, 322, 34, rgba(38, 22, 52), colGold, colGoldDim, 244);
      drawTextCenteredVP(vp, REN_W / 2, 215, "MODO ESPECTADOR - SIN CENTROS URBANOS", colGoldHi, 1);
    } else if (!kingMode && !netOverlay) {
      static const char* kCat[4] = {"TERR", "EDIF", "DEFE", "NATU"};
      for (int c = 0; c < 4; ++c) {
        int x0 = 6 + c * 62;
        bool act = (activeCat == (ToolCategory)c);
        drawBoxBorderVP(vp, x0, 182, 58, 17, act ? rgba(118, 72, 26) : colPanel, act ? colGoldHi : colGold, 242);
        drawTextCenteredVP(vp, x0 + 29, 187, kCat[c], act ? colGoldHi : colCream, 1);
      }

      drawBoxBorderVP(vp, 256, 182, 64, 17, colPanel, colGoldDim, 235);
      drawTextCenteredVP(vp, 288, 187, kTools[selectedTool].shortCode, colGoldHi, 1);

      drawBoxBorderVP(vp, 324, 182, 96, 17, rgba(46, 98, 46), colGoldHi, 248);
      drawTextCenteredVP(vp, 372, 187, "PONER (A)", colCream, 1);

      drawMedievalPanelVP(vp, 4, 200, REN_W - 8, 38, colPanel, colGold, colGoldDim, 242);
      for (size_t i = 0; i < catTools.size() && i < 8; ++i) {
        ToolId tid = catTools[i];
        int sx = 6 + (int)i * 52;
        bool sel = (!demolishMode && selectedTool == tid);
        drawBoxBorderVP(vp, sx, 203, 49, 32, sel ? rgba(122, 76, 28) : colPanelHi, sel ? colGoldHi : colGoldDim, 248);
        drawToolIconVP(vp, sx + 11, 204, tid, playerColor);
      }
    } else if (kingMode && !netOverlay) {
      drawMedievalPanelVP(vp, 6, 204, 320, 32, colPanel, colGold, colGoldDim, 242);
      if (world.gameMode == MODE_COMBAT) {
        char kStr[64];
        std::snprintf(kStr, sizeof(kStr), "HP %d/100 K:%d | A:ESPADA MINUS:CAB Y:OBRA", shownHp, world.kingKills);
        drawTextCenteredVP(vp, 166, 216, kStr, colGoldHi, 1);
      } else {
        drawTextCenteredVP(vp, 166, 216, "STICK: MOVER | MINUS: CABALLO | L: GALOPE | Y: OBRA", colGoldHi, 1);
      }
      drawBoxBorderVP(vp, 332, 204, 89, 32, rgba(132, 36, 32), colGoldHi, 250);
      drawTextCenteredVP(vp, 376, 216, "ESPADA (A)", colGoldHi, 1);
    }

    if (netOverlay) {
      drawMedievalPanelVP(vp, 24, 16, 380, 208, colPanel, colGoldHi, colGold, 248);
      drawTextVP(vp, 34, 26, "CROSSPLAY WEB / VITA / 3DS / WII U", colGoldHi, 1);
      drawBoxBorderVP(vp, 332, 20, 66, 20, rgba(120, 42, 32), colGoldHi, 252);
      drawTextCenteredVP(vp, 365, 26, "CERRAR", colCream, 1);

      char ipLine[72];
      std::snprintf(ipLine, sizeof(ipLine), "IP WIIU:%s | %s", net.localIp, net.statusMsg);
      drawTextVP(vp, 34, 44, ipLine, net.connected ? rgba(112, 224, 128) : colCream, 1);
      drawTextVP(vp, 34, 54, "CODIGO DE SALA:", colGold, 1);

      // Room code controls (y: 64..86)
      drawBoxBorderVP(vp, 32, 64, 28, 22, colPanelHi, colGold, 250);
      drawTextCenteredVP(vp, 46, 71, "<", colCream, 1);
      drawBoxBorderVP(vp, 64, 64, 80, 22, rgba(44, 32, 20), colGoldDim, 250);
      char pfx[8];
      std::snprintf(pfx, sizeof(pfx), "%.5s", net.roomCode);
      drawTextCenteredVP(vp, 104, 71, pfx, colGoldHi, 1);
      for (int c = 0; c < 4; ++c) {
        int cx = 148 + c * 30;
        drawBoxBorderVP(vp, cx, 64, 26, 22, rgba(96, 58, 22), colGoldHi, 250);
        char chS[2] = {net.roomCode[5 + c] ? net.roomCode[5 + c] : '0', '\0'};
        drawTextCenteredVP(vp, cx + 13, 71, chS, colGoldHi, 1);
      }
      drawBoxBorderVP(vp, 270, 64, 28, 22, colPanelHi, colGold, 250);
      drawTextCenteredVP(vp, 284, 71, ">", colCream, 1);
      drawBoxBorderVP(vp, 306, 64, 90, 22, net.aiBotEnabled ? rgba(92, 62, 22) : colPanelHi, colGold, 250);
      drawTextCenteredVP(vp, 351, 71, "BOT IA", net.aiBotEnabled ? colGoldHi : colCream, 1);

      // IPv4 octets (y: 94..118)
      for (int k = 0; k < 4; ++k) {
        int ox = 32 + k * 60;
        bool sel = (netSelOctet == k);
        drawBoxBorderVP(vp, ox, 94, 54, 24, sel ? rgba(110, 68, 24) : colPanelHi,
                        sel ? colGoldHi : colGoldDim, 250);
        char ob[8];
        std::snprintf(ob, sizeof(ob), "%03u", (unsigned)net.targetIp[k]);
        drawTextCenteredVP(vp, ox + 27, 102, ob, sel ? colGoldHi : colCream, 1);
      }
      drawTextVP(vp, 278, 102, "IP PC / HOST", rgba(212, 196, 160), 1);

      // -10 / -1 / +1 / +10 / DESCON (y: 122..146)
      drawBoxBorderVP(vp, 32, 122, 56, 24, colPanelHi, colGold, 248);
      drawTextCenteredVP(vp, 60, 130, "-10", colCream, 1);
      drawBoxBorderVP(vp, 92, 122, 56, 24, colPanelHi, colGold, 248);
      drawTextCenteredVP(vp, 120, 130, "-1", colCream, 1);
      drawBoxBorderVP(vp, 152, 122, 56, 24, colPanelHi, colGold, 248);
      drawTextCenteredVP(vp, 180, 130, "+1", colCream, 1);
      drawBoxBorderVP(vp, 212, 122, 56, 24, colPanelHi, colGold, 248);
      drawTextCenteredVP(vp, 240, 130, "+10", colCream, 1);
      drawBoxBorderVP(vp, 278, 122, 118, 24, colPanelHi, colCrimson, 248);
      drawTextCenteredVP(vp, 337, 130, "DESCONECTAR", rgba(255, 166, 156), 1);

      // Connect actions (y: 154..182)
      drawBoxBorderVP(vp, 32, 154, 116, 28, rgba(42, 92, 46), colGoldHi, 252);
      drawTextCenteredVP(vp, 90, 164, "HOST LAN :19450", colCream, 1);
      drawBoxBorderVP(vp, 156, 154, 116, 28, rgba(36, 72, 118), colGoldHi, 252);
      drawTextCenteredVP(vp, 214, 164, "TCP :19450", colCream, 1);
      drawBoxBorderVP(vp, 280, 154, 116, 28, rgba(96, 56, 28), colGoldHi, 252);
      drawTextCenteredVP(vp, 338, 164, "WEB :3000", colGoldHi, 1);

      // Peers strip
      char peersStr[80];
      int cnt = net.activePeerCount();
      if (cnt == 0) {
        std::snprintf(peersStr, sizeof(peersStr), "SOLO TU (WIIU) | [X] MODO:%s",
                      world.gameMode == MODE_COMBAT ? "PELEAS" : "PACIFICO");
      } else {
        int off = std::snprintf(peersStr, sizeof(peersStr), "[%s] EN SALA(%d):",
                                world.gameMode == MODE_COMBAT ? "PELEAS" : "PAZ", cnt);
        for (int p = 0; p < CrossplayNetManager::MAX_PEERS && off < 64; ++p) {
          if (net.peers[p].active) {
            off += std::snprintf(peersStr + off, sizeof(peersStr) - off, " [%s]",
                                 CrossplayNetManager::platformTag(net.peers[p].platform));
          }
        }
      }
      drawTextVP(vp, 34, 196, peersStr, colCream, 1);
    }
    } // end else (!modeSelectOverlay)

    if (toastTimer > 0.0f && toastMsg[0] != '\0') {
      int tw = measureTextWidth(toastMsg, 1) + 16;
      drawMedievalPanelVP(vp, (REN_W - tw) / 2, 28, tw, 18, colPanel, colGoldHi, colGold, 240);
      drawTextCenteredVP(vp, REN_W / 2, 33, toastMsg, colGoldHi, 1);
    }

    // ================== OUTPUT TO WII U GAMEPAD (854x480) & TV (1280x720) ==================
    for (int y = 0; y < REN_H; ++y) {
      const uint32_t* srcRow = renderFB + y * REN_W;
      int dy = y * 2;
      int ty = y * 3;
      for (int x = 0; x < REN_W; ++x) {
        uint32_t px = toWiiURgba(srcRow[x]);
        int dx = x * 2;
        OSScreenPutPixelEx(SCREEN_DRC, dx,     dy,     px);
        OSScreenPutPixelEx(SCREEN_DRC, dx + 1, dy,     px);
        OSScreenPutPixelEx(SCREEN_DRC, dx,     dy + 1, px);
        OSScreenPutPixelEx(SCREEN_DRC, dx + 1, dy + 1, px);

        int tx = x * 3;
        if (tx + 2 < 1280) {
          for (int sy = 0; sy < 3; ++sy) {
            OSScreenPutPixelEx(SCREEN_TV, tx,     ty + sy, px);
            OSScreenPutPixelEx(SCREEN_TV, tx + 1, ty + sy, px);
            OSScreenPutPixelEx(SCREEN_TV, tx + 2, ty + sy, px);
          }
        }
      }
    }

    DCFlushRange(tvBuf, tvBufSize);
    DCFlushRange(drcBuf, drcBufSize);
    OSScreenFlipBuffersEx(SCREEN_TV);
    OSScreenFlipBuffersEx(SCREEN_DRC);
  }

  net.shutdown();
  audio.shutdown();
  MEMFreeToDefaultHeap(tvBuf);
  MEMFreeToDefaultHeap(drcBuf);
  OSScreenShutdown();
  WHBUnmountSdCard();
  WHBProcShutdown();
  return 0;
}
