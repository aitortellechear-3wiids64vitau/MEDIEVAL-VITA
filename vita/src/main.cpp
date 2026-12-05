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
#include "renderer3d.hpp"
#include "world.hpp"
#include "models.hpp"
#include "audio_vita.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

constexpr int DISPLAY_STRIDE = 960;
constexpr int FB_PIXELS = DISPLAY_STRIDE * SCREEN_H;
constexpr size_t FB_BYTES_SINGLE = (size_t)FB_PIXELS * sizeof(uint32_t);
// Align each framebuffer to 256 KB (0x40000) for CDRAM allocation
constexpr size_t ALIGN_256K(size_t n) { return (n + 0x3FFFFU) & ~0x3FFFFU; }
constexpr size_t FB_SLOT_BYTES = ALIGN_256K(FB_BYTES_SINGLE);

constexpr const char* SAVE_DIR = "ux0:data/ReinoDeBolsillo";
constexpr const char* SAVE_FILE = "ux0:data/ReinoDeBolsillo/reino.bin";
constexpr uint32_t SAVE_MAGIC = 0x52444256U; // "RDBV"
constexpr uint32_t SAVE_VER = 1;

enum ScreenState : uint8_t {
  STATE_TITLE = 0,
  STATE_PLAYING,
  STATE_MENU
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

  // Rebuild house-bound villagers deterministically from houses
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

inline float applyDeadzone(uint8_t raw) {
  float v = ((float)raw - 128.0f) / 127.0f;
  if (std::fabs(v) < 0.16f) return 0.0f;
  return std::clamp(v, -1.0f, 1.0f);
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

  // Allocate CDRAM double framebuffer
  SceUID fbMemId = sceKernelAllocMemBlock("ReinoFB", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                                          (SceSize)(FB_SLOT_BYTES * 2), nullptr);
  void* fbBase = nullptr;
  sceKernelGetMemBlockBase(fbMemId, &fbBase);
  uint32_t* fbPtrs[2] = {
    reinterpret_cast<uint32_t*>(fbBase),
    reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(fbBase) + FB_SLOT_BYTES)
  };
  int fbIdx = 0;

  static float zBuffer[SCREEN_W * SCREEN_H];
  static KingdomWorld world;
  static Renderer3D renderer;
  static VitaAudioEngine audio;

  renderer.init(zBuffer);
  world.generateNaturalWorld(4219U);
  audio.start();

  // Game state
  ScreenState screen = STATE_TITLE;
  bool appRunning = true;
  bool photoMode = false;
  bool demolishMode = false;
  bool kingMode = false;
  bool horseMounted = false;
  uint8_t playerColor = 0;
  uint8_t buildRot = 0;
  ToolCategory activeCat = CAT_EDIFICIOS;
  ToolId selectedTool = TOOL_TOWN_CENTER;

  float camX = 192.0f, camZ = 192.0f;
  float camYaw = 0.72f;
  float camPitch = 0.78f; // ~45 deg
  float camZoom = 14.5f;

  float kingX = 192.0f, kingZ = 192.0f;
  float kingYaw = 0.0f;
  float kingMovePhase = 0.0f;
  float hoofTimer = 0.0f;

  int activeCityIdx = 0;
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

  SceCtrlData ctrl{}, prevCtrl{};
  SceTouchData frontTouch{}, backTouch{};
  bool backTouchActive = false;
  float prevBackX = 0.0f, prevBackY = 0.0f;
  bool frontWasDown = false;
  bool rearHudFlash = false;

  uint64_t lastTimeUs = sceKernelGetProcessTimeWide();
  float totalTime = 0.0f;

  while (appRunning) {
    uint64_t nowUs = sceKernelGetProcessTimeWide();
    float dt = (float)(nowUs - lastTimeUs) * 1e-6f;
    lastTimeUs = nowUs;
    if (dt < 0.001f) dt = 0.016f;
    if (dt > 0.06f) dt = 0.06f;
    totalTime += dt;
    if (toastTimer > 0.0f) toastTimer -= dt;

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
      camZoom = 18.0f;

      bool touchTap = (frontTouch.reportNum > 0 && !frontWasDown);
      frontWasDown = (frontTouch.reportNum > 0);

      if (justPressed(SCE_CTRL_CROSS) || touchTap) {
        audio.triggerSfx(4);
        screen = STATE_PLAYING;
        showToast("REINO INICIADO - PULSA X PARA CONSTRUIR");
      } else if (justPressed(SCE_CTRL_TRIANGLE)) {
        if (loadWorldFromVita(world, kingX, kingZ, playerColor)) {
          camX = kingX;
          camZ = kingZ;
          audio.triggerSfx(4);
          screen = STATE_PLAYING;
          showToast("PARTIDA CARGADA");
        } else {
          showToast("NO HAY PARTIDA GUARDADA");
        }
      } else if (justPressed(SCE_CTRL_SQUARE)) {
        world.generateNaturalWorld(world.seed + 773U);
        audio.triggerSfx(3);
        showToast("NUEVO VALLE MEDIEVAL GENERADO");
      }
    } else if (screen == STATE_MENU) {
      bool touchTap = (frontTouch.reportNum > 0 && !frontWasDown);
      float tx = touchTap ? frontTouch.report[0].x * 0.5f : -1.0f;
      float ty = touchTap ? frontTouch.report[0].y * 0.5f : -1.0f;
      frontWasDown = (frontTouch.reportNum > 0);

      auto hitMenuBtn = [&](int by) {
        return touchTap && tx >= 300 && tx <= 660 && ty >= by && ty <= by + 38;
      };

      if (justPressed(SCE_CTRL_CIRCLE) || justPressed(SCE_CTRL_START) || hitMenuBtn(148)) {
        screen = STATE_PLAYING;
        audio.triggerSfx(3);
      } else if (justPressed(SCE_CTRL_CROSS) || hitMenuBtn(198)) {
        if (saveWorldToVita(world, kingX, kingZ, playerColor)) {
          showToast("REINO GUARDADO EN UX0:DATA");
          audio.triggerSfx(4);
        } else {
          showToast("ERROR AL GUARDAR");
        }
        screen = STATE_PLAYING;
      } else if (justPressed(SCE_CTRL_TRIANGLE) || hitMenuBtn(248)) {
        if (loadWorldFromVita(world, kingX, kingZ, playerColor)) {
          camX = kingX;
          camZ = kingZ;
          showToast("PARTIDA CARGADA");
          audio.triggerSfx(4);
        } else {
          showToast("SIN GUARDADO PREVIO");
        }
        screen = STATE_PLAYING;
      } else if (justPressed(SCE_CTRL_SQUARE) || hitMenuBtn(298)) {
        bool m = !audio.musicEnabled.load();
        audio.musicEnabled.store(m);
        showToast(m ? "MUSICA MEDIEVAL ACTIVADA" : "MUSICA EN PAUSA");
      } else if (justPressed(SCE_CTRL_SELECT) || hitMenuBtn(348)) {
        playerColor = (uint8_t)((playerColor + 1) % 6);
        audio.triggerSfx(3);
        showToast("COLOR DE ESTANDARTE CAMBIADO");
      } else if (hitMenuBtn(398)) {
        world.generateNaturalWorld(world.seed + 1337U);
        kingX = 192.0f; kingZ = 192.0f;
        camX = 192.0f; camZ = 192.0f;
        audio.triggerSfx(3);
        showToast("NUEVO MUNDO NATURAL");
        screen = STATE_PLAYING;
      } else if (hitMenuBtn(448)) {
        appRunning = false;
      }
    } else {
      // STATE_PLAYING
      // Right stick: Camera Orbit & Pitch (25..75 deg)
      float rx = applyDeadzone(ctrl.rx);
      float ry = applyDeadzone(ctrl.ry);
      camYaw -= rx * 1.95f * dt;
      camPitch = std::clamp(camPitch + ry * 1.35f * dt, 0.44f, 1.31f);

      // L / R Triggers: Zoom (L = gallop in King Mode when mounted)
      if (!kingMode) {
        if (ctrl.buttons & SCE_CTRL_LTRIGGER) camZoom = std::min(25.0f, camZoom + 10.5f * dt);
        if (ctrl.buttons & SCE_CTRL_RTRIGGER) camZoom = std::max(6.5f, camZoom - 10.5f * dt);
      } else {
        if (ctrl.buttons & SCE_CTRL_RTRIGGER) {
          camZoom -= 8.0f * dt;
          if (camZoom < 6.5f) camZoom = 18.0f;
        }
      }

      // Square: Photo Mode
      if (justPressed(SCE_CTRL_SQUARE)) {
        photoMode = !photoMode;
        audio.triggerSfx(3);
        if (!photoMode) showToast("HUD RESTAURADO");
      }

      // START: Toggle King Mode (unless L+R held -> Menu)
      if (justPressed(SCE_CTRL_START)) {
        if ((ctrl.buttons & (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER)) != 0) {
          screen = STATE_MENU;
          audio.triggerSfx(3);
        } else {
          kingMode = !kingMode;
          if (kingMode) {
            // Ensure King lands on walkable ground near cursor
            int kx = std::clamp((int)std::round(camX), 2, WORLD_SIZE - 3);
            int kz = std::clamp((int)std::round(camZ), 2, WORLD_SIZE - 3);
            if (!world.isBlockedForKing((float)kx, (float)kz, (float)kx, (float)kz)) {
              kingX = (float)kx;
              kingZ = (float)kz;
            }
            camZoom = std::clamp(camZoom, 8.5f, 13.5f);
            showToast("MODO REY (SELECT: CABALLO / L: GALOPE)");
          } else {
            horseMounted = false;
            showToast("MODO ARQUITECTO");
          }
          audio.triggerSfx(3);
        }
      }

      // SELECT: Mount / Dismount Royal Warhorse (in King Mode) or Quick Menu (in Architect)
      if (justPressed(SCE_CTRL_SELECT)) {
        if (kingMode) {
          horseMounted = !horseMounted;
          audio.triggerSfx(5);
          showToast(horseMounted ? "MONTADO EN EL CABALLO REAL" : "DESMONTADO A PIE");
        } else {
          screen = STATE_MENU;
          audio.triggerSfx(3);
        }
      }

      // Circle: Toggle Demolish Mode
      if (justPressed(SCE_CTRL_CIRCLE)) {
        if (photoMode) {
          photoMode = false;
        } else if (!kingMode) {
          demolishMode = !demolishMode;
          audio.triggerSfx(3);
          showToast(demolishMode ? "MODO DEMOLICION ACTIVO" : "MODO CONSTRUCCION");
        }
      }

      // Triangle: Rotate Building 90 deg
      if (justPressed(SCE_CTRL_TRIANGLE) && !kingMode) {
        buildRot = (uint8_t)((buildRot + 1) & 3);
        audio.triggerSfx(3);
      }

      // D-Pad: Category / Tool navigation in Architect Mode, or City Teleport in King Mode
      if (!kingMode) {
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
      } else {
        // Cycle / visit founded cities with D-Pad in King Mode!
        if (!world.cities.empty() && (justPressed(SCE_CTRL_LEFT) || justPressed(SCE_CTRL_RIGHT))) {
          int dir = justPressed(SCE_CTRL_RIGHT) ? 1 : -1;
          activeCityIdx = (activeCityIdx + dir + (int)world.cities.size()) % (int)world.cities.size();
          const City& c = world.cities[activeCityIdx];
          // Place King safely slightly south of Town Center
          float tx = (float)c.gx;
          float tz = (float)c.gz + 1.4f;
          if (!world.isBlockedForKing(tx, tz, tx, tz)) {
            kingX = tx; kingZ = tz;
          } else {
            kingX = (float)c.gx; kingZ = (float)c.gz + 2.2f;
          }
          audio.triggerSfx(4);
          char buf[64];
          std::snprintf(buf, sizeof(buf), "VIAJE A %s", c.name);
          showToast(buf);
        }
      }

      // Left Stick movement
      float lx = applyDeadzone(ctrl.lx);
      float ly = applyDeadzone(ctrl.ly);
      float fwdX = -std::sin(camYaw);
      float fwdZ = -std::cos(camYaw);
      float rightX = std::cos(camYaw);
      float rightZ = -std::sin(camYaw);

      if (kingMode) {
        float moveX = rightX * lx - fwdX * ly;
        float moveZ = rightZ * lx - fwdZ * ly;
        float mag = std::hypot(moveX, moveZ);
        if (mag > 0.05f) {
          moveX /= mag;
          moveZ /= mag;
          bool galloping = horseMounted && ((ctrl.buttons & SCE_CTRL_LTRIGGER) != 0);
          float speed = horseMounted ? (galloping ? 10.5f : 6.6f) : 3.6f;
          float stepX = moveX * speed * dt;
          float stepZ = moveZ * speed * dt;

          // Separate X/Z sliding collision response
          if (!world.isBlockedForKing(kingX + stepX, kingZ, kingX, kingZ)) {
            kingX += stepX;
          }
          if (!world.isBlockedForKing(kingX, kingZ + stepZ, kingX, kingZ)) {
            kingZ += stepZ;
          }
          kingYaw = std::atan2(moveX, moveZ);
          kingMovePhase += dt * (galloping ? 16.0f : (horseMounted ? 11.0f : 8.5f));
          if (horseMounted) {
            hoofTimer -= dt;
            if (hoofTimer <= 0.0f) {
              audio.triggerSfx(5);
              hoofTimer = galloping ? 0.22f : 0.34f;
            }
          }
        }
        camX = kingX;
        camZ = kingZ;
      } else {
        float panSpeed = (9.0f + camZoom * 0.45f) * dt;
        camX += (rightX * lx - fwdX * ly) * panSpeed;
        camZ += (rightZ * lx - fwdZ * ly) * panSpeed;
      }

      // Rear Touchpad (SCE_TOUCH_PORT_BACK): Pan world + right-edge Zoom!
      if (backTouch.reportNum > 0) {
        float bx = (float)backTouch.report[0].x * 0.5f; // 0..960
        float by = (float)backTouch.report[0].y * 0.5f; // 0..544
        rearHudFlash = true;
        if (backTouchActive) {
          float dx = bx - prevBackX;
          float dy = by - prevBackY;
          if (bx > 840.0f) {
            // Right edge zoom strip on Rear Touchpad
            camZoom = std::clamp(camZoom + dy * 0.045f, 6.5f, 25.0f);
          } else if (!kingMode) {
            float sens = 0.032f * (camZoom * 0.08f + 0.6f);
            camX -= (rightX * dx + fwdX * dy) * sens;
            camZ -= (rightZ * dx + fwdZ * dy) * sens;
          } else {
            // In King mode, dragging back pad smoothly rotates camera!
            camYaw -= dx * 0.008f;
          }
        }
        prevBackX = bx;
        prevBackY = by;
        backTouchActive = true;
      } else {
        backTouchActive = false;
      }

      camX = std::clamp(camX, 2.0f, (float)(WORLD_SIZE - 3));
      camZ = std::clamp(camZ, 2.0f, (float)(WORLD_SIZE - 3));

      // Place / Demolish with Cross (X)
      if (!kingMode && justPressed(SCE_CTRL_CROSS)) {
        int gx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
        int gz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);
        if (demolishMode) {
          if (world.demolishAt(gx, gz)) {
            audio.triggerSfx(2);
            showToast("ELEMENTO DEMOLIDO");
          }
        } else {
          bool founded = false;
          world.applyToolAt(gx, gz, selectedTool, buildRot, playerColor, &founded);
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
        }
      }

      // Front Touchscreen interaction (HUD buttons + terrain raycast)
      if (frontTouch.reportNum > 0 && !frontWasDown) {
        float fx = (float)frontTouch.report[0].x * 0.5f;
        float fy = (float)frontTouch.report[0].y * 0.5f;
        bool handledUi = false;

        if (!photoMode) {
          // Top bar buttons
          if (fy <= 44.0f) {
            if (fx >= 690 && fx <= 776) { // MODO REY toggle
              kingMode = !kingMode;
              if (kingMode) {
                int kx = std::clamp((int)std::round(camX), 2, WORLD_SIZE - 3);
                int kz = std::clamp((int)std::round(camZ), 2, WORLD_SIZE - 3);
                if (!world.isBlockedForKing((float)kx, (float)kz, (float)kx, (float)kz)) {
                  kingX = (float)kx; kingZ = (float)kz;
                }
              } else {
                horseMounted = false;
              }
              audio.triggerSfx(3);
              handledUi = true;
            } else if (fx >= 784 && fx <= 864) { // DEMOLISH / AUDIO toggle
              if (kingMode) {
                horseMounted = !horseMounted;
                audio.triggerSfx(5);
              } else {
                demolishMode = !demolishMode;
                audio.triggerSfx(3);
              }
              handledUi = true;
            } else if (fx >= 872 && fx <= 952) { // MENU button
              screen = STATE_MENU;
              audio.triggerSfx(3);
              handledUi = true;
            }
          }

          // Bottom HUD tabs & tools (only in Architect mode)
          if (!handledUi && !kingMode && fy >= 434.0f) {
            if (fy <= 466.0f) {
              // 4 Category tabs: 12..118, 124..230, 236..342, 348..454
              for (int c = 0; c < 4; ++c) {
                float x0 = 12.0f + c * 112.0f;
                if (fx >= x0 && fx <= x0 + 106.0f) {
                  activeCat = (ToolCategory)c;
                  getToolsInCategory(activeCat, catTools);
                  selectedTool = catTools[0];
                  demolishMode = false;
                  audio.triggerSfx(3);
                  handledUi = true;
                  break;
                }
              }
              // Rotate button on right of tab row
              if (!handledUi && fx >= 836 && fx <= 948) {
                buildRot = (uint8_t)((buildRot + 1) & 3);
                audio.triggerSfx(3);
                handledUi = true;
              }
            } else {
              // Tool slots across bottom bar (max 8 slots)
              for (size_t i = 0; i < catTools.size(); ++i) {
                float x0 = 12.0f + (float)i * 116.0f;
                if (fx >= x0 && fx <= x0 + 110.0f) {
                  selectedTool = catTools[i];
                  demolishMode = false;
                  audio.triggerSfx(3);
                  handledUi = true;
                  break;
                }
              }
            }
          }
        } else {
          // Tap anywhere in Photo Mode to exit Photo Mode
          photoMode = false;
          handledUi = true;
        }

        // 3D Terrain Raycast tap -> move cursor / place tool!
        if (!handledUi && !kingMode) {
          Vec3 rOrg, rDir;
          renderer.screenToRay(fx, fy, rOrg, rDir);
          if (rDir.y < -0.05f) {
            float groundH = world.sampleSmoothHeight(camX, camZ);
            float tHit = (groundH - rOrg.y) / rDir.y;
            if (tHit > 1.0f && tHit < 70.0f) {
              int gx = std::clamp((int)std::round(rOrg.x + rDir.x * tHit), 0, WORLD_SIZE - 1);
              int gz = std::clamp((int)std::round(rOrg.z + rDir.z * tHit), 0, WORLD_SIZE - 1);
              camX = (float)gx;
              camZ = (float)gz;
              if (demolishMode) {
                if (world.demolishAt(gx, gz)) audio.triggerSfx(2);
              } else {
                bool founded = false;
                world.applyToolAt(gx, gz, selectedTool, buildRot, playerColor, &founded);
                if (founded) {
                  audio.triggerSfx(4);
                  char buf[64];
                  std::snprintf(buf, sizeof(buf), "CIUDAD FUNDADA: %s", world.cities.back().name);
                  showToast(buf);
                } else {
                  audio.triggerSfx(1);
                }
              }
            }
          }
        }
      }
      frontWasDown = (frontTouch.reportNum > 0);
    }

    // Update villagers
    world.updateVillagers(dt);

    // ================== 3D RENDERING ==================
    uint32_t* fb = fbPtrs[fbIdx];
    float targetH = world.sampleSmoothHeight(camX, camZ) + (kingMode ? 0.55f : 0.0f);
    Vec3 targetPos{camX, targetH, camZ};
    float horizDist = camZoom * std::cos(camPitch);
    float vertDist = camZoom * std::sin(camPitch);
    Vec3 eyePos{
      targetPos.x + std::sin(camYaw) * horizDist,
      targetPos.y + vertDist,
      targetPos.z + std::cos(camYaw) * horizDist
    };

    float farFog = 22.0f + camZoom * 1.45f;
    renderer.beginFrame(fb, eyePos, targetPos, farFog);

    int cursorGx = std::clamp((int)std::round(camX), 0, WORLD_SIZE - 1);
    int cursorGz = std::clamp((int)std::round(camZ), 0, WORLD_SIZE - 1);

    // Draw visible terrain window
    int visRad = std::clamp((int)(camZoom * 1.25f) + 7, 14, 26);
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
        TileType tt = (TileType)world.tileType[id];
        float x0 = (float)gx - 0.5f, x1 = (float)gx + 0.5f;
        float z0 = (float)gz - 0.5f, z1 = (float)gz + 0.5f;

        float h00, h10, h01, h11;
        if (tt == TILE_WATER) {
          float wOff = std::sin(totalTime * 2.1f + (float)gx * 0.5f + (float)gz * 0.5f) * 0.025f;
          h00 = h10 = h01 = h11 = WATER_Y + wOff;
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
        uint8_t tint = (screen == STATE_PLAYING && !kingMode && !photoMode && demolishMode && gx == cursorGx && gz == cursorGz) ? 2 : 0;
        drawObject3D(renderer, ok, {(float)gx, gh, (float)gz}, world.objRot[id], world.objColor[id], totalTime, tint);
      }
    }

    // Draw house-bound villagers inside visible range
    for (const auto& v : world.villagers) {
      if (v.x < (float)minX || v.x > (float)maxX || v.z < (float)minZ || v.z > (float)maxZ) continue;
      float gh = world.sampleSmoothHeight(v.x, v.z);
      drawVillager3D(renderer, v, gh);
    }

    // Draw Ghost Cursor Preview (Architect Mode) OR King + Royal Warhorse (King Mode)
    if (screen == STATE_PLAYING) {
      if (kingMode) {
        float kh = world.sampleSmoothHeight(kingX, kingZ);
        drawKingAndHorse3D(renderer, kingX, kh, kingZ, kingYaw, horseMounted, kingMovePhase);
      } else if (!photoMode) {
        float gh = world.getHeight(cursorGx, cursorGz);
        if (!demolishMode && kTools[selectedTool].obj != OBJ_NONE) {
          drawObject3D(renderer, kTools[selectedTool].obj, {(float)cursorGx, gh + 0.04f, (float)cursorGz},
                       buildRot, playerColor, totalTime, 1);
        } else {
          // Floating golden/crimson selector pillar indicator
          ColorRGB gCol = demolishMode ? ColorRGB{220, 48, 42} : ColorRGB{242, 200, 62};
          renderer.drawBox({(float)cursorGx, gh + 0.10f + std::sin(totalTime * 5.0f) * 0.04f, (float)cursorGz},
                           0.92f, 0.08f, 0.92f, 0.0f, gCol, 0);
        }
      }
    }

    // ================== 2D HUD OVERLAYS ==================
    const uint32_t colPanel   = rgba(28, 22, 16);
    const uint32_t colGold    = rgba(226, 184, 72);
    const uint32_t colGoldHi  = rgba(248, 218, 120);
    const uint32_t colCream   = rgba(242, 230, 200);
    const uint32_t colCrimson = rgba(182, 46, 38);
    const uint32_t colGreen   = rgba(66, 146, 68);

    if (screen == STATE_TITLE) {
      drawBoxBorder(fb, 180, 96, 600, 344, colPanel, colGold, 224);
      drawTextCentered(fb, SCREEN_W / 2, 122, "REINO DE BOLSILLO", colGoldHi, 4);
      drawTextCentered(fb, SCREEN_W / 2, 166, "CONSTRUCTOR MEDIEVAL 3D - PS VITA", colCream, 2);
      drawRect(fb, 240, 194, 480, 2, colGold);

      drawTextCentered(fb, SCREEN_W / 2, 212, "MUNDO NATURAL 384X384 CON RIOS, LAGOS Y BIOMAS", colCream, 2);
      drawTextCentered(fb, SCREEN_W / 2, 234, "FUNDA CIUDADES, ALDEANOS Y CABALGA COMO EL REY", colCream, 2);

      // Interactive Title Buttons
      drawBoxBorder(fb, 290, 268, 380, 40, rgba(96, 44, 24), colGoldHi, 245);
      drawVitaButtonIcon(fb, 306, 280, 'X', colGoldHi);
      drawText(fb, 336, 280, "EMPEZAR NUEVO REINO", colGoldHi, 2);

      bool hasSave = saveFileExists();
      drawBoxBorder(fb, 290, 318, 380, 36, colPanel, hasSave ? colGold : rgba(110, 98, 82), 230);
      drawVitaButtonIcon(fb, 306, 328, 'T', hasSave ? colGreen : rgba(110, 98, 82));
      drawText(fb, 336, 328, hasSave ? "CARGAR REINO GUARDADO" : "SIN PARTIDA GUARDADA", hasSave ? colCream : rgba(130, 120, 108), 2);

      drawBoxBorder(fb, 290, 364, 380, 36, colPanel, colGold, 230);
      drawVitaButtonIcon(fb, 306, 374, 'S', colGold);
      drawText(fb, 336, 374, "CAMBIAR SEMILLA DEL VALLE", colCream, 2);

      drawTextCentered(fb, SCREEN_W / 2, 416, "STICK DER: CAMARA  |  PANEL TRASERO: MOVER/ZOOM", rgba(202, 186, 152), 2);
    } else if (screen == STATE_MENU) {
      drawBoxBorder(fb, 270, 74, 420, 422, colPanel, colGold, 240);
      drawTextCentered(fb, SCREEN_W / 2, 96, "MENU DEL REINO", colGoldHi, 3);
      drawRect(fb, 300, 128, 360, 2, colGold);

      auto menuBtn = [&](int y, const char* txt, char sym, uint32_t borderCol) {
        drawBoxBorder(fb, 300, y, 360, 38, rgba(44, 34, 24), borderCol, 245);
        if (sym) drawVitaButtonIcon(fb, 312, y + 11, sym, borderCol);
        drawText(fb, 340, y + 12, txt, colCream, 2);
      };
      menuBtn(148, "VOLVER AL REINO", 'O', colGold);
      menuBtn(198, "GUARDAR PARTIDA (UX0)", 'X', colGreen);
      menuBtn(248, "CARGAR PARTIDA", 'T', colGold);
      menuBtn(298, audio.musicEnabled.load() ? "MUSICA: ACTIVADA" : "MUSICA: EN PAUSA", 'S', colGold);

      char colLbl[40];
      static const char* kColNames[6] = {"ROJO", "AZUL", "ORO", "VERDE", "PURPURA", "NARANJA"};
      std::snprintf(colLbl, sizeof(colLbl), "ESTANDARTE: %s", kColNames[playerColor % 6]);
      menuBtn(348, colLbl, 0, colGoldHi);
      ColorRGB bc = getPlayerBannerColor(playerColor);
      drawRect(fb, 622, 356, 22, 22, rgba(bc.r, bc.g, bc.b));

      menuBtn(398, "GENERAR NUEVO MUNDO", 0, colGold);
      menuBtn(448, "SALIR AL LIVEAREA", 0, colCrimson);
    } else if (!photoMode) {
      // Top HUD Bar
      drawBoxBorder(fb, 8, 6, SCREEN_W - 16, 38, colPanel, colGold, 225);
      ColorRGB bc = getPlayerBannerColor(playerColor);
      drawRect(fb, 16, 13, 18, 24, rgba(bc.r, bc.g, bc.b));

      char statusBuf[72];
      std::snprintf(statusBuf, sizeof(statusBuf), "CIUDADES:%d  ALDEANOS:%d  (%d,%d)",
                    (int)world.cities.size(), (int)world.villagers.size(), cursorGx, cursorGz);
      drawText(fb, 42, 18, statusBuf, colCream, 2);

      // Mode badge & Rear Touch indicator
      if (rearHudFlash) {
        drawBoxBorder(fb, 540, 10, 138, 30, rgba(42, 74, 114), rgba(142, 206, 255), 240);
        drawText(fb, 550, 18, "PANEL TRAS.", rgba(220, 242, 255), 2);
      }

      // Top-right interactive buttons
      drawBoxBorder(fb, 690, 10, 86, 30, kingMode ? rgba(112, 46, 28) : rgba(48, 38, 26), colGold, 240);
      drawText(fb, 700, 18, kingMode ? "REY ON" : "ARQUIT.", colGoldHi, 2);

      if (kingMode) {
        drawBoxBorder(fb, 784, 10, 80, 30, horseMounted ? rgba(96, 62, 28) : colPanel, colGold, 240);
        drawText(fb, 792, 18, horseMounted ? "CABALLO" : "A PIE", colCream, 2);
      } else {
        drawBoxBorder(fb, 784, 10, 80, 30, demolishMode ? colCrimson : colPanel, demolishMode ? rgba(255, 130, 120) : colGold, 240);
        drawText(fb, 792, 18, "DEMOL.", demolishMode ? rgba(255, 220, 220) : colCream, 2);
      }

      drawBoxBorder(fb, 872, 10, 74, 30, colPanel, colGold, 240);
      drawText(fb, 884, 18, "MENU", colGoldHi, 2);

      if (kingMode) {
        // King Mode HUD bar at bottom
        drawBoxBorder(fb, 12, 476, SCREEN_W - 24, 58, colPanel, colGold, 225);
        drawText(fb, 24, 488, "MODO REY: STICK IZQ CAMINAR | SELECT CABALLO | L GALOPAR | START ARQUITECTO", colGoldHi, 2);
        if (!world.cities.empty()) {
          const City& c = world.cities[activeCityIdx % world.cities.size()];
          int dist = (int)std::hypot((float)c.gx - kingX, (float)c.gz - kingZ);
          char cBuf[80];
          std::snprintf(cBuf, sizeof(cBuf), "BRUJULA: %s (%d M)  |  DPAD IZQ/DER: VIAJAR ENTRE CIUDADES", c.name, dist);
          drawText(fb, 24, 510, cBuf, colCream, 2);
        } else {
          drawText(fb, 24, 510, "AUN NO HAS FUNDADO CIUDADES (USA CENTRO URBANO EN MODO ARQUITECTO)", rgba(204, 188, 152), 2);
        }
      } else {
        // Category tabs row
        static const char* kCatNames[4] = {"TERRENO", "EDIFICIOS", "DEFENSAS", "NATURA"};
        for (int c = 0; c < 4; ++c) {
          int tx = 12 + c * 112;
          bool active = (activeCat == (ToolCategory)c);
          drawBoxBorder(fb, tx, 434, 106, 30, active ? rgba(108, 66, 26) : colPanel, active ? colGoldHi : colGold, 235);
          drawText(fb, tx + 8, 442, kCatNames[c], active ? colGoldHi : colCream, 2);
        }

        // Controls hint + Rotate indicator
        drawBoxBorder(fb, 472, 434, 358, 30, colPanel, colGold, 220);
        drawText(fb, 482, 442, "X:PONER  O:BORRAR  []:FOTO  START:REY", colCream, 2);

        char rotBuf[16];
        std::snprintf(rotBuf, sizeof(rotBuf), "ROT:%d", (int)buildRot * 90);
        drawBoxBorder(fb, 836, 434, 112, 30, colPanel, colGold, 235);
        drawVitaButtonIcon(fb, 842, 441, 'T', colGoldHi);
        drawText(fb, 864, 442, rotBuf, colGoldHi, 2);

        // Catalog Tools Row (up to 8 tools)
        drawBoxBorder(fb, 8, 468, SCREEN_W - 16, 68, colPanel, colGold, 230);
        for (size_t i = 0; i < catTools.size(); ++i) {
          ToolId tid = catTools[i];
          int sx = 14 + (int)i * 116;
          bool sel = (!demolishMode && selectedTool == tid);
          drawBoxBorder(fb, sx, 474, 110, 56, sel ? rgba(114, 72, 26) : rgba(38, 30, 22),
                        sel ? colGoldHi : rgba(144, 116, 60), 240);
          drawTextCentered(fb, sx + 55, 482, kTools[tid].shortCode, sel ? colGoldHi : colGold, 2);
          // Second short label trimmed cleanly
          char lbl[12];
          std::snprintf(lbl, sizeof(lbl), "%.9s", kTools[tid].name);
          drawTextCentered(fb, sx + 55, 504, lbl, sel ? colCream : rgba(198, 184, 154), 1);
        }
      }
    }

    // Toast notification banner
    if (toastTimer > 0.0f && toastMsg[0] != '\0' && !photoMode) {
      int tw = measureTextWidth(toastMsg, 2) + 28;
      int tx = (SCREEN_W - tw) / 2;
      drawBoxBorder(fb, tx, 52, tw, 30, rgba(24, 18, 12), colGoldHi, 235);
      drawTextCentered(fb, SCREEN_W / 2, 60, toastMsg, colGoldHi, 2);
    }

    // Present framebuffer to PS Vita screen
    SceDisplayFrameBuf frameBuf{};
    frameBuf.size = sizeof(frameBuf);
    frameBuf.base = fb;
    frameBuf.pitch = DISPLAY_STRIDE;
    frameBuf.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    frameBuf.width = SCREEN_W;
    frameBuf.height = SCREEN_H;
    sceDisplaySetFrameBuf(&frameBuf, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    fbIdx ^= 1;
  }

  audio.stop();
  sceKernelFreeMemBlock(fbMemId);
  sceKernelExitProcess(0);
  return 0;
}
