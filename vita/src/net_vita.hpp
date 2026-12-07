#pragma once
#include <psp2/sysmodule.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include "world.hpp"

// Native PS Vita TCP LAN Multiplayer + Optional AI Companion Bot
struct VitaNetManager {
  static constexpr uint16_t NET_PORT = 19450;
  static constexpr uint32_t PKT_MAGIC = 0x52444E31U; // "RDN1"

  enum Role : uint8_t {
    ROLE_OFFLINE = 0,
    ROLE_HOST,
    ROLE_CLIENT
  };

  enum PktType : uint8_t {
    PKT_HELLO = 1,
    PKT_WORLD_INIT = 2,
    PKT_TOOL = 3,
    PKT_DEMOLISH = 4,
    PKT_CURSOR = 5,
    PKT_SET_TILE_RAW = 6
  };

#pragma pack(push, 1)
  struct NetPacket {
    uint32_t magic;
    uint8_t type;
    uint8_t a;       // toolId / playerColor / flags
    uint8_t b;       // rot / kingMode / tileType
    uint8_t c;       // colorIdx
    int16_t gx;      // grid x or encoded int16
    int16_t gz;      // grid z or encoded int16
    int16_t hq;      // quantized height
    uint16_t extra;  // seed low / etc.
    uint32_t seed;   // full 32-bit world seed for PKT_WORLD_INIT
  };
#pragma pack(pop)

  bool netInitialized = false;
  Role role = ROLE_OFFLINE;
  bool connected = false;
  bool connecting = false;
  float connectTimer = 0.0f;

  int listenSock = -1;
  int peerSock = -1;

  char localIp[32] = "0.0.0.0";
  uint8_t targetIp[4] = {192, 168, 1, 100};
  char roomCode[16] = "VITA-0000";
  char statusMsg[64] = "DESCONECTADO";

  // Ring/linear RX buffer for framed packets
  uint8_t rxBuf[4096]{};
  int rxLen = 0;

  // Remote player state rendered in 3D world
  PeerMarker remotePeer{false, 192.0f, 192.0f, 1, false, "ALIADO"};
  float cursorSendTimer = 0.0f;

  // Optional Solo AI Companion Bot for local multiplayer testing/coop
  bool aiBotEnabled = false;
  float aiTimer = 0.0f;
  float aiGoalX = 196.0f;
  float aiGoalZ = 196.0f;
  uint32_t aiRng = 5511993U;

  // Initial sync queue when Host accepts Client
  bool syncActive = false;
  int syncCursor = 0;

  bool initSystemNet() {
    if (netInitialized) {
      refreshLocalIp();
      return true;
    }
    sceSysmoduleLoadModule(SCE_SYSMODULE_NET);

    alignas(64) static uint8_t s_netMem[512 * 1024];
    SceNetInitParam param{};
    param.memory = s_netMem;
    param.size = sizeof(s_netMem);
    param.flags = 0;
    int r = sceNetInit(&param);
    if (r < 0 && (uint32_t)r != 0x80410002U) { // allow already initialized
      std::snprintf(statusMsg, sizeof(statusMsg), "ERROR RED: 0X%08X", (unsigned)r);
      return false;
    }
    sceNetCtlInit();
    netInitialized = true;
    refreshLocalIp();
    return true;
  }

  void refreshLocalIp() {
    SceNetCtlInfo info{};
    if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) >= 0 && info.ip_address[0] != '\0') {
      std::snprintf(localIp, sizeof(localIp), "%s", info.ip_address);
      unsigned o0 = 192, o1 = 168, o2 = 1, o3 = 1;
      if (std::sscanf(localIp, "%u.%u.%u.%u", &o0, &o1, &o2, &o3) == 4) {
        targetIp[0] = (uint8_t)o0;
        targetIp[1] = (uint8_t)o1;
        targetIp[2] = (uint8_t)o2;
        if (role == ROLE_OFFLINE && targetIp[3] == 100 && o3 == 100) targetIp[3] = 101;
        std::snprintf(roomCode, sizeof(roomCode), "VITA-%02X%02X", o2 & 0xFFU, o3 & 0xFFU);
      }
    } else {
      std::snprintf(localIp, sizeof(localIp), "SIN WI-FI");
      std::snprintf(roomCode, sizeof(roomCode), "VITA-0000");
    }
  }

  void applyRoomCodeSuffix(uint16_t hexCode) {
    targetIp[2] = (uint8_t)((hexCode >> 8) & 0xFFU);
    targetIp[3] = (uint8_t)(hexCode & 0xFFU);
  }

  void closeSockets() {
    if (peerSock >= 0) {
      sceNetSocketClose(peerSock);
      peerSock = -1;
    }
    if (listenSock >= 0) {
      sceNetSocketClose(listenSock);
      listenSock = -1;
    }
    connected = false;
    connecting = false;
    syncActive = false;
    rxLen = 0;
    if (!aiBotEnabled) remotePeer.active = false;
  }

  void disconnect() {
    closeSockets();
    role = ROLE_OFFLINE;
    std::snprintf(statusMsg, sizeof(statusMsg), "DESCONECTADO");
  }

  void shutdown() {
    disconnect();
    if (netInitialized) {
      sceNetCtlTerm();
      sceNetTerm();
      netInitialized = false;
    }
  }

  static void setNonBlocking(int sock) {
    int nbio = 1;
    sceNetSetsockopt(sock, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &nbio, (unsigned int)sizeof(nbio));
  }

  bool startHost() {
    if (!initSystemNet()) return false;
    closeSockets();

    listenSock = sceNetSocket("ReinoHost", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
    if (listenSock < 0) {
      std::snprintf(statusMsg, sizeof(statusMsg), "NO SE PUDO ABRIR PUERTO");
      return false;
    }

    int reuse = 1;
    sceNetSetsockopt(listenSock, SCE_NET_SOL_SOCKET, SCE_NET_SO_REUSEADDR, &reuse, (unsigned int)sizeof(reuse));
    setNonBlocking(listenSock);

    SceNetSockaddrIn sa{};
    sa.sin_len = sizeof(sa);
    sa.sin_family = SCE_NET_AF_INET;
    sa.sin_port = sceNetHtons(NET_PORT);
    sa.sin_addr.s_addr = 0; // INADDR_ANY

    if (sceNetBind(listenSock, (const SceNetSockaddr*)&sa, (unsigned int)sizeof(sa)) < 0 ||
        sceNetListen(listenSock, 2) < 0) {
      closeSockets();
      std::snprintf(statusMsg, sizeof(statusMsg), "FALLO BIND/LISTEN");
      return false;
    }

    role = ROLE_HOST;
    std::snprintf(statusMsg, sizeof(statusMsg), "HOST ACTIVO: %s", roomCode);
    return true;
  }

  bool startJoin() {
    if (!initSystemNet()) return false;
    closeSockets();

    peerSock = sceNetSocket("ReinoClient", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
    if (peerSock < 0) {
      std::snprintf(statusMsg, sizeof(statusMsg), "ERROR SOCKET CLIENTE");
      return false;
    }
    setNonBlocking(peerSock);

    char ipStr[32];
    std::snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u",
                  targetIp[0], targetIp[1], targetIp[2], targetIp[3]);

    SceNetSockaddrIn sa{};
    sa.sin_len = sizeof(sa);
    sa.sin_family = SCE_NET_AF_INET;
    sa.sin_port = sceNetHtons(NET_PORT);
    sceNetInetPton(SCE_NET_AF_INET, ipStr, &sa.sin_addr);

    int rc = sceNetConnect(peerSock, (const SceNetSockaddr*)&sa, (unsigned int)sizeof(sa));
    role = ROLE_CLIENT;
    connecting = true;
    connected = false;
    connectTimer = 0.0f;

    if (rc >= 0) {
      connected = true;
      connecting = false;
      std::snprintf(statusMsg, sizeof(statusMsg), "CONECTADO A %s", ipStr);
    } else {
      std::snprintf(statusMsg, sizeof(statusMsg), "CONECTANDO A %s...", ipStr);
    }
    return true;
  }

  bool sendPacket(const NetPacket& pkt) {
    if (peerSock < 0 || (!connected && !connecting)) return false;
    int sent = sceNetSend(peerSock, &pkt, (unsigned int)sizeof(pkt), 0);
    return sent == (int)sizeof(pkt);
  }

  void sendHello(uint8_t colorIdx, float x, float z) {
    NetPacket p{};
    p.magic = PKT_MAGIC;
    p.type = PKT_HELLO;
    p.a = colorIdx;
    p.gx = (int16_t)std::clamp((int)std::round(x), 0, WORLD_SIZE - 1);
    p.gz = (int16_t)std::clamp((int)std::round(z), 0, WORLD_SIZE - 1);
    sendPacket(p);
  }

  void sendWorldInit(uint32_t seed) {
    NetPacket p{};
    p.magic = PKT_MAGIC;
    p.type = PKT_WORLD_INIT;
    p.seed = seed;
    sendPacket(p);
  }

  void sendTool(int gx, int gz, ToolId tool, uint8_t rot, uint8_t colorIdx) {
    if (!connected) return;
    NetPacket p{};
    p.magic = PKT_MAGIC;
    p.type = PKT_TOOL;
    p.a = (uint8_t)tool;
    p.b = rot;
    p.c = colorIdx;
    p.gx = (int16_t)gx;
    p.gz = (int16_t)gz;
    sendPacket(p);
  }

  void sendDemolish(int gx, int gz) {
    if (!connected) return;
    NetPacket p{};
    p.magic = PKT_MAGIC;
    p.type = PKT_DEMOLISH;
    p.gx = (int16_t)gx;
    p.gz = (int16_t)gz;
    sendPacket(p);
  }

  void sendCursor(float x, float z, uint8_t colorIdx, bool kingMode) {
    if (!connected) return;
    NetPacket p{};
    p.magic = PKT_MAGIC;
    p.type = PKT_CURSOR;
    p.a = colorIdx;
    p.b = kingMode ? 1 : 0;
    p.gx = (int16_t)std::clamp((int)std::round(x * 16.0f), 0, 32000);
    p.gz = (int16_t)std::clamp((int)std::round(z * 16.0f), 0, 32000);
    sendPacket(p);
  }

  // Pump non-blocking sockets + optional AI companion bot
  // Returns true if world terrain/minimap changed remotely (caller should refresh minimap)
  bool update(float dt, KingdomWorld& world, float localX, float localZ, uint8_t localColor, bool localKing,
              bool& outWorldReset, char* outNotice, size_t noticeLen) {
    outWorldReset = false;
    bool changedTerrain = false;

    // 1) Host accepting incoming guest
    if (role == ROLE_HOST && listenSock >= 0 && peerSock < 0) {
      SceNetSockaddrIn cliAddr{};
      unsigned int cliLen = (unsigned int)sizeof(cliAddr);
      int ns = sceNetAccept(listenSock, (SceNetSockaddr*)&cliAddr, &cliLen);
      if (ns >= 0) {
        peerSock = ns;
        setNonBlocking(peerSock);
        connected = true;
        connecting = false;
        rxLen = 0;
        sendWorldInit(world.seed);
        sendHello(localColor, localX, localZ);
        syncActive = true;
        syncCursor = 0;
        remotePeer.active = true;
        std::snprintf(statusMsg, sizeof(statusMsg), "ALIADO CONECTADO!");
        if (outNotice) std::snprintf(outNotice, noticeLen, "JUGADOR CONECTADO A TU SALA");
      }
    }

    // 2) Client finishing non-blocking TCP handshake
    if (role == ROLE_CLIENT && connecting && peerSock >= 0) {
      connectTimer += dt;
      NetPacket probe{};
      probe.magic = PKT_MAGIC;
      probe.type = PKT_HELLO;
      probe.a = localColor;
      probe.gx = (int16_t)std::clamp((int)std::round(localX), 0, WORLD_SIZE - 1);
      probe.gz = (int16_t)std::clamp((int)std::round(localZ), 0, WORLD_SIZE - 1);
      int r = sceNetSend(peerSock, &probe, (unsigned int)sizeof(probe), 0);
      if (r == (int)sizeof(probe)) {
        connected = true;
        connecting = false;
        remotePeer.active = true;
        std::snprintf(statusMsg, sizeof(statusMsg), "EN LINEA EN SALA");
        if (outNotice) std::snprintf(outNotice, noticeLen, "CONECTADO A LA SALA MULTIJUGADOR");
      } else if (connectTimer > 5.5f) {
        closeSockets();
        role = ROLE_OFFLINE;
        std::snprintf(statusMsg, sizeof(statusMsg), "TIEMPO AGOTADO");
        if (outNotice) std::snprintf(outNotice, noticeLen, "NO SE ENCONTRO HOST EN ESA IP");
      }
    }

    // 3) Host progressive world-sync burst (sends up to 48 non-empty objects per frame without stuttering)
    if (role == ROLE_HOST && connected && syncActive) {
      int sentCount = 0;
      const int totalTiles = WORLD_SIZE * WORLD_SIZE;
      while (syncCursor < totalTiles && sentCount < 48) {
        int id = syncCursor++;
        if (world.objKind[id] != OBJ_NONE && world.objKind[id] < OBJ_WILD_PINE) {
          NetPacket sp{};
          sp.magic = PKT_MAGIC;
          sp.type = PKT_SET_TILE_RAW;
          sp.a = world.objKind[id];
          sp.b = world.objRot[id];
          sp.c = world.objColor[id];
          sp.gx = (int16_t)(id % WORLD_SIZE);
          sp.gz = (int16_t)(id / WORLD_SIZE);
          sp.hq = world.heightQ[id];
          sp.extra = world.tileType[id];
          if (!sendPacket(sp)) {
            --syncCursor;
            break;
          }
          ++sentCount;
        }
      }
      if (syncCursor >= totalTiles) syncActive = false;
    }

    // 4) Periodic cursor broadcast (10 Hz)
    if (connected) {
      cursorSendTimer += dt;
      if (cursorSendTimer >= 0.10f) {
        cursorSendTimer = 0.0f;
        sendCursor(localX, localZ, localColor, localKing);
      }
    }

    // 5) Non-blocking receive & packet dispatch
    if (peerSock >= 0 && connected) {
      int space = (int)sizeof(rxBuf) - rxLen;
      if (space > 0) {
        int n = sceNetRecv(peerSock, rxBuf + rxLen, (unsigned int)space, 0);
        if (n > 0) {
          rxLen += n;
        } else if (n == 0) {
          closeSockets();
          role = ROLE_OFFLINE;
          std::snprintf(statusMsg, sizeof(statusMsg), "ALIADO DESCONECTADO");
          if (outNotice) std::snprintf(outNotice, noticeLen, "EL OTRO JUGADOR SALIO");
        }
      }

      int offset = 0;
      while (rxLen - offset >= (int)sizeof(NetPacket)) {
        NetPacket pkt{};
        std::memcpy(&pkt, rxBuf + offset, sizeof(NetPacket));
        if (pkt.magic != PKT_MAGIC) {
          ++offset;
          continue;
        }
        offset += (int)sizeof(NetPacket);

        if (pkt.type == PKT_HELLO) {
          remotePeer.active = true;
          remotePeer.colorIdx = pkt.a % 6;
          remotePeer.x = (float)pkt.gx;
          remotePeer.z = (float)pkt.gz;
        } else if (pkt.type == PKT_WORLD_INIT && role == ROLE_CLIENT) {
          world.generateNaturalWorld(pkt.seed);
          outWorldReset = true;
          changedTerrain = true;
          if (outNotice) std::snprintf(outNotice, noticeLen, "MUNDO SINCRONIZADO CON HOST");
        } else if (pkt.type == PKT_TOOL) {
          ToolId tid = (ToolId)(pkt.a % TOOL_COUNT);
          bool founded = false;
          world.applyToolAt(pkt.gx, pkt.gz, tid, pkt.b & 3, pkt.c % 6, &founded);
          if (tid <= TOOL_ELEV_DOWN) changedTerrain = true;
          if (founded && outNotice) {
            std::snprintf(outNotice, noticeLen, "ALIADO FUNDO %s", world.cities.back().name);
          }
        } else if (pkt.type == PKT_DEMOLISH) {
          world.demolishAt(pkt.gx, pkt.gz);
        } else if (pkt.type == PKT_CURSOR) {
          remotePeer.active = true;
          remotePeer.colorIdx = pkt.a % 6;
          remotePeer.isKing = (pkt.b != 0);
          remotePeer.x = (float)pkt.gx / 16.0f;
          remotePeer.z = (float)pkt.gz / 16.0f;
        } else if (pkt.type == PKT_SET_TILE_RAW && role == ROLE_CLIENT) {
          if (world.inBounds(pkt.gx, pkt.gz)) {
            int id = KingdomWorld::idx(pkt.gx, pkt.gz);
            world.tileType[id] = (uint8_t)pkt.extra;
            world.heightQ[id] = pkt.hq;
            world.objKind[id] = pkt.a;
            world.objRot[id] = pkt.b & 3;
            world.objColor[id] = pkt.c % 6;
            if (pkt.a == OBJ_HOUSE_A || pkt.a == OBJ_HOUSE_B) {
              world.spawnVillagersForHouse(pkt.gx, pkt.gz, pkt.c % 6);
            }
            changedTerrain = true;
          }
        }
      }
      if (offset > 0) {
        if (offset < rxLen) std::memmove(rxBuf, rxBuf + offset, (size_t)(rxLen - offset));
        rxLen -= offset;
      }
    }

    // 6) Optional Solo AI Companion Bot (simulates live multiplayer co-builder!)
    if (aiBotEnabled && !connected) {
      remotePeer.active = true;
      remotePeer.colorIdx = (uint8_t)((localColor + 2) % 6);
      float dx = aiGoalX - remotePeer.x;
      float dz = aiGoalZ - remotePeer.z;
      float d = std::hypot(dx, dz);
      if (d > 0.15f) {
        float sp = std::min(d, 3.2f * dt);
        remotePeer.x += (dx / d) * sp;
        remotePeer.z += (dz / d) * sp;
      }
      aiTimer -= dt;
      if (aiTimer <= 0.0f) {
        aiTimer = 2.4f;
        aiRng = aiRng * 1664525U + 1013904223U;
        int gx = std::clamp((int)std::round(aiGoalX), 4, WORLD_SIZE - 5);
        int gz = std::clamp((int)std::round(aiGoalZ), 4, WORLD_SIZE - 5);
        static const ToolId kBotTools[6] = {
          TOOL_HOUSE_A, TOOL_HOUSE_B, TOOL_TOWER, TOOL_BANNER, TOOL_OAK, TOOL_MARKET
        };
        if (world.objKind[KingdomWorld::idx(gx, gz)] == OBJ_NONE &&
            world.tileType[KingdomWorld::idx(gx, gz)] != TILE_WATER) {
          ToolId bt = kBotTools[(aiRng >> 8) % 6];
          world.applyToolAt(gx, gz, bt, (uint8_t)((aiRng >> 4) & 3), remotePeer.colorIdx, nullptr);
        }
        int ox = ((int)((aiRng >> 16) % 13)) - 6;
        int oz = ((int)((aiRng >> 22) % 13)) - 6;
        aiGoalX = std::clamp(localX + (float)ox, 6.0f, (float)(WORLD_SIZE - 7));
        aiGoalZ = std::clamp(localZ + (float)oz, 6.0f, (float)(WORLD_SIZE - 7));
      }
    } else if (!connected) {
      remotePeer.active = false;
    }

    return changedTerrain;
  }
};
