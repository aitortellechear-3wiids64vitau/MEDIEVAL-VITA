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

      uint32_t ratio = (uint32_t)(((uint64_t)SAMPLE_RATE << 16) / 48000ULL);
      AXSetVoiceSrcType(v, AX_VOICE_SRC_TYPE_LINEAR);
      AXVoiceSrc src{};
      src.ratio = ratio;
      AXSetVoiceSrc(v, &src);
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

  renderer.init(zBuffer);
  world.generateNaturalWorld(4219U);
  rebuildMinimapWiiU(world, minimapCache);
  audio.init();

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
    if (continuous && gx == lastPaintGx && gz == lastPaintGz) return;
    lastPaintGx = gx; lastPaintGz = gz;
    if (demolishMode) {
      if (world.demolishAt(gx, gz)) {
        audio.synth.triggerSfx(2);
        if (!continuous) showToast("ELEMENTO DEMOLIDO");
      }
      return;
    }
    bool founded = false;
    world.applyToolAt(gx, gz, selectedTool, buildRot, playerColor, &founded);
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

    u32 bDown = (vpadErr == VPAD_READ_SUCCESS) ? vpad.trigger : 0;
    u32 bHeld = (vpadErr == VPAD_READ_SUCCESS) ? vpad.hold : 0;

    float lx = (std::fabs(vpad.leftStick.x) > 0.14f) ? vpad.leftStick.x : 0.0f;
    float ly = (std::fabs(vpad.leftStick.y) > 0.14f) ? vpad.leftStick.y : 0.0f;
    float rx = (std::fabs(vpad.rightStick.x) > 0.14f) ? vpad.rightStick.x : 0.0f;
    float ry = (std::fabs(vpad.rightStick.y) > 0.14f) ? vpad.rightStick.y : 0.0f;

    camYaw -= rx * 2.1f * dt;
    camPitch = std::clamp(camPitch - ry * 1.4f * dt, 0.44f, 1.30f);

    if (bHeld & VPAD_BUTTON_ZL) camZoom = std::min(22.0f, camZoom + 10.0f * dt);
    if (bHeld & VPAD_BUTTON_ZR) camZoom = std::max(6.0f, camZoom - 10.0f * dt);

    if (bDown & VPAD_BUTTON_Y) {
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

    if (bDown & VPAD_BUTTON_MINUS) {
      if (kingMode) {
        horseMounted = !horseMounted;
        audio.synth.triggerSfx(5);
        showToast(horseMounted ? "MONTADO EN CABALLO REAL" : "DESMONTADO A PIE");
      } else {
        playerColor = (uint8_t)((playerColor + 1) % 6);
        audio.synth.triggerSfx(3);
      }
    }

    if (bDown & VPAD_BUTTON_PLUS) {
      if (saveWorldWiiU(world, kingX, kingZ, playerColor)) showToast("REINO GUARDADO EN SD");
      else showToast("NO HAY TARJETA SD");
      audio.synth.triggerSfx(4);
    }

    if ((bDown & VPAD_BUTTON_B) && !kingMode) {
      demolishMode = !demolishMode;
      audio.synth.triggerSfx(3);
    }
    if ((bDown & VPAD_BUTTON_X) && !kingMode) {
      buildRot = (uint8_t)((buildRot + 1) & 3);
      audio.synth.triggerSfx(3);
    }

    if (!kingMode) {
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

    if (kingMode) {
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
    } else {
      float panSp = (7.2f + camZoom * 0.35f) * dt;
      camX += (rightX * lx + fwdX * ly) * panSp;
      camZ += (rightZ * lx + fwdZ * ly) * panSp;
    }
    camX = std::clamp(camX, 2.0f, (float)(WORLD_SIZE - 3));
    camZ = std::clamp(camZ, 2.0f, (float)(WORLD_SIZE - 3));

    if (!kingMode) {
      int cursorGx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
      int cursorGz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);
      if (bDown & VPAD_BUTTON_A) {
        lastPaintGx = -1; lastPaintGz = -1;
        placeAt(cursorGx, cursorGz, false);
      } else if ((bHeld & VPAD_BUTTON_A) && (selectedTool <= TOOL_ELEV_DOWN || demolishMode)) {
        placeAt(cursorGx, cursorGz, true);
      }
    }

    // Wii U GamePad Touchscreen (mapped to REN_W x REN_H = 427x240)
    bool touchDown = (vpadErr == VPAD_READ_SUCCESS && vpad.tpNormal.touched != 0);
    if (touchDown && !touchWasDown) {
      VPADTouchData tp{};
      VPADGetTPCalibratedPoint(VPAD_CHAN_0, &tp, &vpad.tpNormal);
      int tx = std::clamp((int)tp.x / 3, 0, REN_W - 1); // 1280..0 calibrated to ~427x240
      int ty = std::clamp((int)tp.y / 3, 0, REN_H - 1);
      // Note VPADGetTPCalibratedPoint outputs 1280x720 coordinates by default
      if (!kingMode && tx >= 356 && tx <= 420 && ty >= 4 && ty <= 68) {
        camX = std::clamp((float)((tx - 356) * WORLD_SIZE) / (float)MINIMAP_SZ, 2.0f, (float)(WORLD_SIZE - 3));
        camZ = std::clamp((float)((ty - 4) * WORLD_SIZE) / (float)MINIMAP_SZ, 2.0f, (float)(WORLD_SIZE - 3));
        audio.synth.triggerSfx(3);
      } else if (ty <= 24) {
        if (tx >= 204 && tx <= 254) {
          kingMode = !kingMode;
          if (kingMode) { kingX = camX; kingZ = camZ; } else horseMounted = false;
          audio.synth.triggerSfx(3);
        } else if (tx >= 258 && tx <= 308) {
          if (kingMode) { horseMounted = !horseMounted; audio.synth.triggerSfx(5); }
          else { demolishMode = !demolishMode; audio.synth.triggerSfx(3); }
        } else if (tx >= 312 && tx <= 354) {
          if (saveWorldWiiU(world, kingX, kingZ, playerColor)) showToast("GUARDADO SD");
          audio.synth.triggerSfx(4);
        }
      } else if (!kingMode && ty >= 182 && ty <= 200) {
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
      } else if (!kingMode && ty >= 202 && ty <= 238) {
        int slot = (tx - 6) / 52;
        if (slot >= 0 && slot < (int)catTools.size()) {
          selectedTool = catTools[slot];
          demolishMode = false;
          audio.synth.triggerSfx(3);
        }
      }
    }
    touchWasDown = touchDown;

    world.updateVillagers(dt);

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
      }
    }

    for (const auto& v : world.villagers) {
      if (v.x < (float)minX || v.x > (float)maxX || v.z < (float)minZ || v.z > (float)maxZ) continue;
      float gh = world.sampleSmoothHeight(v.x, v.z);
      if (renderer.isPointVisible({v.x, gh + 0.3f, v.z}, 1.2f)) drawVillager3D(renderer, v, gh);
    }

    if (kingMode) {
      drawKingAndHorse3D(renderer, kingX, world.sampleSmoothHeight(kingX, kingZ), kingZ,
                         kingYaw, horseMounted, kingMovePhase, playerColor);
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

    drawMedievalPanelVP(vp, 4, 4, 348, 20, colPanel, colGold, colGoldDim, 232);
    ColorRGB bc = getPlayerBannerColor(playerColor);
    drawRectVP(vp, 8, 7, 10, 14, rgba(bc.r, bc.g, bc.b));
    char hdr[48];
    std::snprintf(hdr, sizeof(hdr), "WIIU C:%d A:%d %dFPS",
                  (int)world.cities.size(), (int)world.villagers.size(), currentFps);
    drawTextVP(vp, 22, 10, hdr, colCream, 1);

    drawBoxBorderVP(vp, 204, 6, 50, 16, kingMode ? rgba(118, 48, 24) : colPanelHi, colGold, 245);
    drawTextCenteredVP(vp, 229, 10, kingMode ? "REY" : "OBRA", colGoldHi, 1);

    drawBoxBorderVP(vp, 258, 6, 50, 16, demolishMode ? colCrimson : colPanelHi, colGold, 245);
    drawTextCenteredVP(vp, 283, 10, kingMode ? (horseMounted ? "JINET" : "PIE") : "DEL", colCream, 1);

    drawBoxBorderVP(vp, 312, 6, 38, 16, rgba(46, 98, 46), colGold, 245);
    drawTextCenteredVP(vp, 331, 10, "SAVE", colCream, 1);

    // Minimap (64x64 top-right)
    drawBoxBorderVP(vp, 354, 2, MINIMAP_SZ + 4, MINIMAP_SZ + 4, colPanel, colGold, 255);
    for (int y = 0; y < MINIMAP_SZ; ++y) {
      std::memcpy(renderFB + (4 + y) * REN_W + 356, minimapCache + y * MINIMAP_SZ, MINIMAP_SZ * sizeof(uint32_t));
    }
    for (const auto& c : world.cities) {
      drawRectVP(vp, 356 + (c.gx * MINIMAP_SZ) / WORLD_SIZE - 1,
                 4 + (c.gz * MINIMAP_SZ) / WORLD_SIZE - 1, 3, 3, colGoldHi);
    }
    drawRectVP(vp, 356 + (cursorGx * MINIMAP_SZ) / WORLD_SIZE - 1,
               4 + (cursorGz * MINIMAP_SZ) / WORLD_SIZE - 1, 3, 3, rgba(255, 255, 255));

    if (!kingMode) {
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
    } else {
      drawMedievalPanelVP(vp, 6, 206, REN_W - 12, 30, colPanel, colGold, colGoldDim, 242);
      drawTextCenteredVP(vp, REN_W / 2, 217, "STICK IZQ: MOVER | MINUS: CABALLO | L: GALOPE | Y: OBRA", colGoldHi, 1);
    }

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

  audio.shutdown();
  MEMFreeToDefaultHeap(tvBuf);
  MEMFreeToDefaultHeap(drcBuf);
  OSScreenShutdown();
  WHBUnmountSdCard();
  WHBProcShutdown();
  return 0;
}
