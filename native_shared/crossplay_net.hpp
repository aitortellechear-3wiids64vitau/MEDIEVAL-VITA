#pragma once
#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined(__vita__)
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
#elif defined(__3DS__)
#include <3ds.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#elif defined(__WIIU__)
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <nn/ac.h>
#include <nsysnet/_socket.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

// Cross-platform Multiplayer Networking Engine for PS Vita, Nintendo 3DS, Nintendo Wii U, and Web Server
// Supports:
//  1) Direct Wi-Fi LAN Multi-Peer Host/Join (TCP Port 19450, CPX2 little-endian 48-byte packets)
//     -> Connects PS Vita <-> 3DS <-> Wii U directly OR to PC server.ts (which bridges Web clients!)
//  2) HTTP Room Bridge (TCP Port 3000, /api/crossplay/join, push, poll?fmt=txt)
//     -> Connects PS Vita / 3DS / Wii U to any Web Room Code hosted on server.ts
struct CrossplayNetManager {
  static constexpr uint16_t TCP_PORT = 19450;
  static constexpr uint16_t HTTP_PORT = 3000;
  static constexpr uint32_t CPX_MAGIC = 0x43505832U; // "CPX2"
  static constexpr int PKT_BYTES = 48;
  static constexpr int MAX_PEERS = 6;

  enum Role : uint8_t {
    ROLE_OFFLINE = 0,
    ROLE_HOST_LAN,
    ROLE_CLIENT_TCP,
    ROLE_CLIENT_HTTP
  };

  enum PktType : uint8_t {
    PKT_JOIN = 1,
    PKT_WORLD_INIT = 2,
    PKT_TOOL = 3,
    PKT_DEMOLISH = 4,
    PKT_CURSOR = 5,
    PKT_SET_TILE_RAW = 6,
    PKT_CLEAR = 7,
    PKT_PEER_LEFT = 8,
    PKT_PVP_HIT = 9,
    PKT_MATCH_END = 10
  };

  struct CpxPacket {
    uint32_t magic = CPX_MAGIC;
    uint8_t type = 0;
    uint8_t platform = 0;
    uint8_t slot = 0;
    uint8_t a = 0;
    uint8_t b = 0;
    uint8_t c = 0;
    int16_t gx = 0;
    int16_t gz = 0;
    int16_t hq = 0;
    uint16_t extra = 0;
    uint32_t seed = 0;
    char name[14]{};
    char roomCode[12]{};
  };

  struct HostSlot {
    int sock = -1;
    uint8_t slotId = 0;
    uint8_t platform = PLAT_VITA;
    uint8_t colorIdx = 0;
    bool greeted = false;
    bool syncActive = false;
    int syncCursor = 0;
    uint8_t rxBuf[1024]{};
    int rxLen = 0;
    char name[16]{};
    uint8_t hp = 100;
    uint8_t aliveState = 0; // 0=alive, 1=respawn(30s), 2=spectator
    float respawnTimer = 0.0f;
    bool isKing = false;
    float x = 192.0f;
    float z = 192.0f;
    float hitCooldown = 0.0f;
    uint8_t prevSentSec = 255;
  };

  struct HttpAction {
    uint8_t kind = 0; // 1=tool, 2=demo, 3=hit, 4=selfDead, 5=rematch, 6=gmode
    int16_t gx = 0;
    int16_t gz = 0;
    uint8_t toolId = 0;
    uint8_t rot = 0;
    uint8_t colorIdx = 0;
  };

  uint8_t localPlatform =
#if defined(__vita__)
      PLAT_VITA;
#elif defined(__3DS__)
      PLAT_3DS;
#elif defined(__WIIU__)
      PLAT_WIIU;
#else
      PLAT_WEB;
#endif

  bool netInitialized = false;
  Role role = ROLE_OFFLINE;
  bool connected = false;
  bool connecting = false;
  float connectTimer = 0.0f;

  int listenSock = -1;
  int clientSock = -1;
  HostSlot hostSlots[MAX_PEERS]{};

  char localIp[32] = "0.0.0.0";
  uint8_t targetIp[4] = {192, 168, 1, 100};
  char roomCode[12] = "VITA-MAIN";
  char localName[14] = "CONSOLA";
  char playerId[24] = "CONSOLA_1";
  char statusMsg[64] = "DESCONECTADO";

  uint8_t rxBuf[4096]{};
  int rxLen = 0;

  PeerMarker peers[MAX_PEERS]{};
  float cursorSendTimer = 0.0f;

  // HTTP Crossplay Bridge State (non-blocking TCP state machine on HTTP_PORT 3000)
  enum HttpPhase : uint8_t {
    HTTP_IDLE = 0,
    HTTP_CONNECTING,
    HTTP_WAIT_RESP
  };
  enum HttpOp : uint8_t {
    OP_NONE = 0,
    OP_JOIN,
    OP_PUSH,
    OP_POLL
  };
  HttpPhase httpPhase = HTTP_IDLE;
  HttpOp httpOp = OP_NONE;
  int httpSock = -1;
  float httpOpTimer = 0.0f;
  float httpPollCooldown = 0.0f;
  float httpCursorAccum = 0.0f;
  int httpLastSeq = 0;
  bool httpJoined = false;
  char httpRx[16384]{};
  int httpRxLen = 0;
  HttpAction pendingActions[32]{};
  int pendingActionCount = 0;

  // Solo / Multiplayer AI Bot (Ally in Peace OR Rival City+Barracks Empire in Combat)
  bool aiBotEnabled = false;
  bool aiRivalMode = true;
  int aiCityGx = -1;
  int aiCityGz = -1;
  uint8_t aiStep = 0;
  float aiTimer = 0.0f;
  float aiGoalX = 212.0f;
  float aiGoalZ = 208.0f;
  uint32_t aiRng = 5511993U;

  // Real Multiplayer PvP State (excluded from AI bots)
  uint8_t localSlot = 250; // Host uses 250; TCP/HTTP clients use server-assigned slot (1..249)
  int pvpHp = 100;
  uint8_t pvpAliveState = 0; // 0=alive, 1=respawn(30s), 2=spectator
  float pvpRespawnSec = 0.0f;
  bool pvpMatchEnded = false;
  bool pvpYouWon = false;
  uint8_t pvpWinnerSlot = 0;
  uint8_t pvpWinnerColor = 0;
  int pvpTotalPlayers = 1;
  int pvpSurvivors = 1;
  int pvpTownCenters = 0;
  char pvpWinnerName[16]{};
  bool pvpRespawnTeleportPending = false;
  float pvpRespawnX = 192.0f;
  float pvpRespawnZ = 192.0f;
  bool pvpForceExitKing = false;
  float hostLocalHitCooldown = 0.0f;
  uint8_t hostLocalPrevSec = 255;

#if defined(__3DS__)
  u32* socMem = nullptr;
#endif

  static inline const char* platformTag(uint8_t plat) {
    switch (plat & 3) {
      case PLAT_WEB: return "WEB";
      case PLAT_VITA: return "VITA";
      case PLAT_3DS: return "3DS";
      case PLAT_WIIU: return "WIIU";
      default: return "RED";
    }
  }

  // Explicit Little-Endian serialization (critical for Big-Endian Wii U PowerPC interoperability!)
  static inline void putU16LE(uint8_t* dst, uint16_t v) {
    dst[0] = (uint8_t)(v & 0xFFU);
    dst[1] = (uint8_t)((v >> 8) & 0xFFU);
  }
  static inline void putI16LE(uint8_t* dst, int16_t v) {
    putU16LE(dst, (uint16_t)v);
  }
  static inline void putU32LE(uint8_t* dst, uint32_t v) {
    dst[0] = (uint8_t)(v & 0xFFU);
    dst[1] = (uint8_t)((v >> 8) & 0xFFU);
    dst[2] = (uint8_t)((v >> 16) & 0xFFU);
    dst[3] = (uint8_t)((v >> 24) & 0xFFU);
  }
  static inline uint16_t getU16LE(const uint8_t* src) {
    return (uint16_t)src[0] | ((uint16_t)src[1] << 8);
  }
  static inline int16_t getI16LE(const uint8_t* src) {
    return (int16_t)getU16LE(src);
  }
  static inline uint32_t getU32LE(const uint8_t* src) {
    return (uint32_t)src[0] | ((uint32_t)src[1] << 8) | ((uint32_t)src[2] << 16) | ((uint32_t)src[3] << 24);
  }

  static void encodePacket(const CpxPacket& p, uint8_t* out48) {
    std::memset(out48, 0, PKT_BYTES);
    putU32LE(out48 + 0, CPX_MAGIC);
    out48[4] = p.type;
    out48[5] = p.platform;
    out48[6] = p.slot;
    out48[7] = p.a;
    out48[8] = p.b;
    out48[9] = p.c;
    putI16LE(out48 + 10, p.gx);
    putI16LE(out48 + 12, p.gz);
    putI16LE(out48 + 14, p.hq);
    putU16LE(out48 + 16, p.extra);
    putU32LE(out48 + 18, p.seed);
    std::memcpy(out48 + 22, p.name, 14);
    std::memcpy(out48 + 36, p.roomCode, 12);
    out48[35] = '\0';
    out48[47] = '\0';
  }

  static void decodePacket(const uint8_t* in48, CpxPacket& p) {
    p.magic = getU32LE(in48 + 0);
    p.type = in48[4];
    p.platform = in48[5];
    p.slot = in48[6];
    p.a = in48[7];
    p.b = in48[8];
    p.c = in48[9];
    p.gx = getI16LE(in48 + 10);
    p.gz = getI16LE(in48 + 12);
    p.hq = getI16LE(in48 + 14);
    p.extra = getU16LE(in48 + 16);
    p.seed = getU32LE(in48 + 18);
    std::memcpy(p.name, in48 + 22, 14);
    p.name[13] = '\0';
    std::memcpy(p.roomCode, in48 + 36, 12);
    p.roomCode[11] = '\0';
  }

  void setDefaultIdentity() {
    std::snprintf(localName, sizeof(localName), "%s", platformTag(localPlatform));
    std::snprintf(playerId, sizeof(playerId), "%s_%04X", platformTag(localPlatform),
                  (unsigned)((uintptr_t)this & 0xFFFFU));
  }

  // Room code preset cycling for fast console input without keyboard
  void cycleRoomPreset(int dir) {
    static const char* kPresets[] = {
      "VITA-MAIN", "VITA-1001", "VITA-2026", "VITA-4829", "REINO-01", "REINO-42"
    };
    static constexpr int N = 6;
    int cur = 0;
    for (int i = 0; i < N; ++i) {
      if (std::strcmp(roomCode, kPresets[i]) == 0) { cur = i; break; }
    }
    cur = (cur + dir + N) % N;
    std::snprintf(roomCode, sizeof(roomCode), "%s", kPresets[cur]);
  }

  void adjustRoomSuffixChar(int pos, int delta) {
    // Format "VITA-XXXX" (indices 5..8)
    static const char* kChars = "ABCDEFGHJKLMNPQRSTUVWXYZ0123456789";
    static constexpr int N = 34;
    if (std::strlen(roomCode) < 9 || roomCode[4] != '-') {
      std::snprintf(roomCode, sizeof(roomCode), "VITA-4829");
    }
    int idx = 5 + std::clamp(pos, 0, 3);
    int found = 0;
    for (int i = 0; i < N; ++i) {
      if (kChars[i] == roomCode[idx]) { found = i; break; }
    }
    found = (found + delta + N) % N;
    roomCode[idx] = kChars[found];
    roomCode[9] = '\0';
  }

  // Platform socket helpers
  static int sockCreateTcp() {
#if defined(__vita__)
    return sceNetSocket("ReinoTcp", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
#else
    return ::socket(AF_INET, SOCK_STREAM, 0);
#endif
  }

  static void sockClose(int& s) {
    if (s < 0) return;
#if defined(__vita__)
    sceNetSocketClose(s);
#elif defined(__WIIU__)
    ::close(s);
#else
    ::close(s);
#endif
    s = -1;
  }

  static void sockSetNonBlocking(int s) {
    if (s < 0) return;
#if defined(__vita__)
    int nbio = 1;
    sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &nbio, (unsigned int)sizeof(nbio));
#elif defined(__WIIU__)
    int nbio = 1;
    setsockopt(s, SOL_SOCKET, SO_NBIO, &nbio, (socklen_t)sizeof(nbio));
#else
    int flags = fcntl(s, F_GETFL, 0);
    if (flags >= 0) fcntl(s, F_SETFL, flags | O_NONBLOCK);
#endif
  }

  static void sockSetReuseAddr(int s) {
    if (s < 0) return;
    int reuse = 1;
#if defined(__vita__)
    sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_REUSEADDR, &reuse, (unsigned int)sizeof(reuse));
#else
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &reuse, (socklen_t)sizeof(reuse));
#endif
  }

  static int sockConnectIpPort(int s, const char* ipStr, uint16_t port) {
#if defined(__vita__)
    SceNetSockaddrIn sa{};
    sa.sin_len = sizeof(sa);
    sa.sin_family = SCE_NET_AF_INET;
    sa.sin_port = sceNetHtons(port);
    sceNetInetPton(SCE_NET_AF_INET, ipStr, &sa.sin_addr);
    return sceNetConnect(s, (const SceNetSockaddr*)&sa, (unsigned int)sizeof(sa));
#else
    struct sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    inet_pton(AF_INET, ipStr, &sa.sin_addr);
    return ::connect(s, (const struct sockaddr*)&sa, (socklen_t)sizeof(sa));
#endif
  }

  static int sockSend(int s, const void* buf, int len) {
#if defined(__vita__)
    return sceNetSend(s, buf, (unsigned int)len, 0);
#else
    return (int)::send(s, buf, (size_t)len, 0);
#endif
  }

  static int sockRecv(int s, void* buf, int len) {
#if defined(__vita__)
    return sceNetRecv(s, buf, (unsigned int)len, 0);
#else
    return (int)::recv(s, buf, (size_t)len, 0);
#endif
  }

  bool initSystemNet() {
    if (localName[0] == '\0') setDefaultIdentity();
    if (netInitialized) {
      refreshLocalIp();
      return true;
    }
    setDefaultIdentity();
#if defined(__vita__)
    sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    alignas(64) static uint8_t s_netMem[512 * 1024];
    SceNetInitParam param{};
    param.memory = s_netMem;
    param.size = sizeof(s_netMem);
    param.flags = 0;
    int r = sceNetInit(&param);
    if (r < 0 && (uint32_t)r != 0x80410002U) {
      std::snprintf(statusMsg, sizeof(statusMsg), "ERROR RED VITA: 0X%08X", (unsigned)r);
      return false;
    }
    sceNetCtlInit();
    netInitialized = true;
#elif defined(__3DS__)
    if (!socMem) {
      socMem = (u32*)memalign(0x1000, 0x100000);
      if (!socMem) {
        std::snprintf(statusMsg, sizeof(statusMsg), "SIN MEMORIA SOC");
        return false;
      }
      Result rc = socInit(socMem, 0x100000);
      if (R_FAILED(rc)) {
        std::free(socMem);
        socMem = nullptr;
        std::snprintf(statusMsg, sizeof(statusMsg), "WI-FI 3DS NO CONECTADO");
        return false;
      }
    }
    netInitialized = true;
#elif defined(__WIIU__)
    ACInitialize();
    BOOL acConn = FALSE;
    ACIsApplicationConnected(&acConn);
    if (!acConn) ACConnectAsync();
    socket_lib_init();
    netInitialized = true;
#endif
    refreshLocalIp();
    return true;
  }

  void refreshLocalIp() {
#if defined(__vita__)
    SceNetCtlInfo info{};
    if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) >= 0 && info.ip_address[0] != '\0') {
      std::snprintf(localIp, sizeof(localIp), "%s", info.ip_address);
      unsigned o0 = 192, o1 = 168, o2 = 1, o3 = 1;
      if (std::sscanf(localIp, "%u.%u.%u.%u", &o0, &o1, &o2, &o3) == 4) {
        targetIp[0] = (uint8_t)o0;
        targetIp[1] = (uint8_t)o1;
        targetIp[2] = (uint8_t)o2;
      }
    } else {
      std::snprintf(localIp, sizeof(localIp), "SIN WI-FI");
    }
#elif defined(__3DS__)
    uint32_t ip32 = (uint32_t)gethostid();
    if (ip32 != 0 && ip32 != 0xFFFFFFFFU) {
      uint8_t b[4]{};
      std::memcpy(b, &ip32, 4);
      std::snprintf(localIp, sizeof(localIp), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
      targetIp[0] = b[0];
      targetIp[1] = b[1];
      targetIp[2] = b[2];
    } else {
      std::snprintf(localIp, sizeof(localIp), "SIN WI-FI");
    }
#elif defined(__WIIU__)
    uint32_t ip32 = 0;
    ACGetAssignedAddress(&ip32);
    if (ip32 != 0) {
      uint8_t b[4]{};
      std::memcpy(b, &ip32, 4);
      std::snprintf(localIp, sizeof(localIp), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
      targetIp[0] = b[0];
      targetIp[1] = b[1];
      targetIp[2] = b[2];
    } else {
      std::snprintf(localIp, sizeof(localIp), "SIN WI-FI");
    }
#endif
    if (localIp[0] != 'S') {
      unsigned o3 = 1;
      std::sscanf(localIp, "%*u.%*u.%*u.%u", &o3);
      std::snprintf(playerId, sizeof(playerId), "%s_%03u", platformTag(localPlatform), o3 & 0xFFU);
    }
  }

  void clearPeers() {
    for (int i = 0; i < MAX_PEERS; ++i) peers[i] = PeerMarker{};
  }

  int activePeerCount() const {
    int n = 0;
    for (int i = 0; i < MAX_PEERS; ++i) {
      if (peers[i].active) ++n;
    }
    return n;
  }

  int activeRealPeerCount() const {
    if (role == ROLE_OFFLINE) return 0;
    int n = 0;
    for (int i = 0; i < MAX_PEERS; ++i) {
      if (aiBotEnabled && i == MAX_PEERS - 1) continue;
      if (peers[i].active) ++n;
    }
    return n;
  }

  bool isRealMultiplayer() const {
    return (role != ROLE_OFFLINE) && (connected || httpJoined) && activeRealPeerCount() >= 1;
  }

  void resetPvpLocalState() {
    pvpHp = 100;
    pvpAliveState = 0;
    pvpRespawnSec = 0.0f;
    pvpMatchEnded = false;
    pvpYouWon = false;
    pvpWinnerSlot = 0;
    pvpWinnerColor = 0;
    pvpTotalPlayers = 1 + activeRealPeerCount();
    pvpSurvivors = pvpTotalPlayers;
    pvpWinnerName[0] = '\0';
    pvpRespawnTeleportPending = false;
    pvpForceExitKing = false;
    hostLocalHitCooldown = 0.0f;
    hostLocalPrevSec = 255;
    for (int i = 0; i < MAX_PEERS; ++i) {
      hostSlots[i].hp = 100;
      hostSlots[i].aliveState = 0;
      hostSlots[i].respawnTimer = 0.0f;
      hostSlots[i].hitCooldown = 0.0f;
      hostSlots[i].prevSentSec = 255;
      peers[i].hp = 100;
      peers[i].aliveState = 0;
      peers[i].respawnSec = 0;
      peers[i].swingTimer = 0.0f;
    }
  }

  PeerMarker* findOrAllocPeer(uint8_t slotId, uint8_t plat, const char* nameStr) {
    if (slotId != 0) {
      for (int i = 0; i < MAX_PEERS; ++i) {
        if (peers[i].active && peers[i].slot == slotId) {
          peers[i].idleTimer = 0.0f;
          if (nameStr && nameStr[0]) std::snprintf(peers[i].name, sizeof(peers[i].name), "%s", nameStr);
          return &peers[i];
        }
      }
    }
    for (int i = 0; i < MAX_PEERS; ++i) {
      if (!peers[i].active) {
        peers[i] = PeerMarker{};
        peers[i].active = true;
        peers[i].slot = slotId;
        peers[i].platform = plat & 3;
        std::snprintf(peers[i].name, sizeof(peers[i].name), "%s",
                      (nameStr && nameStr[0]) ? nameStr : platformTag(plat));
        return &peers[i];
      }
    }
    return &peers[0];
  }

  void removePeerBySlot(uint8_t slotId) {
    for (int i = 0; i < MAX_PEERS; ++i) {
      if (peers[i].active && peers[i].slot == slotId) {
        peers[i] = PeerMarker{};
      }
    }
  }

  void closeSockets() {
    sockClose(clientSock);
    sockClose(listenSock);
    sockClose(httpSock);
    for (int i = 0; i < MAX_PEERS; ++i) {
      sockClose(hostSlots[i].sock);
      hostSlots[i] = HostSlot{};
    }
    connected = false;
    connecting = false;
    rxLen = 0;
    httpPhase = HTTP_IDLE;
    httpOp = OP_NONE;
    httpJoined = false;
    httpLastSeq = 0;
    httpRxLen = 0;
    pendingActionCount = 0;
    localSlot = 250;
    resetPvpLocalState();
    if (!aiBotEnabled) clearPeers();
  }

  void disconnect() {
    closeSockets();
    role = ROLE_OFFLINE;
    std::snprintf(statusMsg, sizeof(statusMsg), "DESCONECTADO");
  }

  void shutdown() {
    disconnect();
    if (netInitialized) {
#if defined(__vita__)
      sceNetCtlTerm();
      sceNetTerm();
#elif defined(__3DS__)
      socExit();
      if (socMem) { std::free(socMem); socMem = nullptr; }
#elif defined(__WIIU__)
      socket_lib_finish();
      ACFinalize();
#endif
      netInitialized = false;
    }
  }

  // 1) HOST LAN MULTI-CONSOLE (Vita / 3DS / Wii U can host up to 6 players on port 19450!)
  bool startHostLan() {
    if (!initSystemNet()) return false;
    aiBotEnabled = false;
    clearPeers();
    closeSockets();

    listenSock = sockCreateTcp();
    if (listenSock < 0) {
      std::snprintf(statusMsg, sizeof(statusMsg), "ERROR ABRIENDO PUERTO 19450");
      return false;
    }
    sockSetReuseAddr(listenSock);
    sockSetNonBlocking(listenSock);

#if defined(__vita__)
    SceNetSockaddrIn sa{};
    sa.sin_len = sizeof(sa);
    sa.sin_family = SCE_NET_AF_INET;
    sa.sin_port = sceNetHtons(TCP_PORT);
    sa.sin_addr.s_addr = 0;
    int bRes = sceNetBind(listenSock, (const SceNetSockaddr*)&sa, (unsigned int)sizeof(sa));
    int lRes = (bRes >= 0) ? sceNetListen(listenSock, 4) : -1;
#else
    struct sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(TCP_PORT);
    sa.sin_addr.s_addr = INADDR_ANY;
    int bRes = ::bind(listenSock, (const struct sockaddr*)&sa, (socklen_t)sizeof(sa));
    int lRes = (bRes >= 0) ? ::listen(listenSock, 4) : -1;
#endif
    if (bRes < 0 || lRes < 0) {
      closeSockets();
      std::snprintf(statusMsg, sizeof(statusMsg), "FALLO BIND/LISTEN 19450");
      return false;
    }

    localSlot = 250;
    role = ROLE_HOST_LAN;
    connected = true;
    std::snprintf(statusMsg, sizeof(statusMsg), "HOST LAN %s:%u", localIp, (unsigned)TCP_PORT);
    return true;
  }

  // 2) JOIN DIRECT TCP (connects to Console Host OR PC server.ts on port 19450!)
  bool startJoinTcp() {
    if (!initSystemNet()) return false;
    aiBotEnabled = false;
    clearPeers();
    closeSockets();

    clientSock = sockCreateTcp();
    if (clientSock < 0) {
      std::snprintf(statusMsg, sizeof(statusMsg), "ERROR SOCKET TCP");
      return false;
    }
    sockSetNonBlocking(clientSock);

    char ipStr[32];
    std::snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u",
                  targetIp[0], targetIp[1], targetIp[2], targetIp[3]);

    int rc = sockConnectIpPort(clientSock, ipStr, TCP_PORT);
    role = ROLE_CLIENT_TCP;
    connecting = true;
    connected = false;
    connectTimer = 0.0f;

    if (rc >= 0) {
      connected = true;
      connecting = false;
      std::snprintf(statusMsg, sizeof(statusMsg), "TCP CONECTADO %s", roomCode);
    } else {
      std::snprintf(statusMsg, sizeof(statusMsg), "CONECTANDO TCP %s...", ipStr);
    }
    return true;
  }

  // 3) JOIN WEB+CONSOLE HTTP CROSSPLAY SERVER (connects to PC/LAN server.ts on port 3000!)
  bool startJoinHttpServer() {
    if (!initSystemNet()) return false;
    aiBotEnabled = false;
    clearPeers();
    closeSockets();

    role = ROLE_CLIENT_HTTP;
    connecting = true;
    connected = false;
    httpJoined = false;
    httpPhase = HTTP_IDLE;
    httpOp = OP_NONE;
    httpPollCooldown = 0.0f;
    connectTimer = 0.0f;
    std::snprintf(statusMsg, sizeof(statusMsg), "SALA WEB %s EN %u.%u.%u.%u:3000",
                  roomCode, targetIp[0], targetIp[1], targetIp[2], targetIp[3]);
    return true;
  }

  bool sendRawPktToSock(int s, const CpxPacket& pkt) {
    if (s < 0) return false;
    uint8_t buf[PKT_BYTES];
    encodePacket(pkt, buf);
    int sent = sockSend(s, buf, PKT_BYTES);
    return sent == PKT_BYTES;
  }

  void broadcastToAllHostPeers(const CpxPacket& pkt, int excludeSlotIdx = -1) {
    for (int i = 0; i < MAX_PEERS; ++i) {
      if (i == excludeSlotIdx || hostSlots[i].sock < 0) continue;
      sendRawPktToSock(hostSlots[i].sock, pkt);
    }
  }

  void sendJoinTcp(uint8_t colorIdx, float x, float z, bool kingMode) {
    CpxPacket p{};
    p.type = PKT_JOIN;
    p.platform = localPlatform;
    p.a = colorIdx;
    p.b = kingMode ? 1 : 0;
    p.gx = (int16_t)std::clamp((int)std::round(x), 0, WORLD_SIZE - 1);
    p.gz = (int16_t)std::clamp((int)std::round(z), 0, WORLD_SIZE - 1);
    std::snprintf(p.name, sizeof(p.name), "%s", localName);
    std::snprintf(p.roomCode, sizeof(p.roomCode), "%s", roomCode);
    sendRawPktToSock(clientSock, p);
  }

  void sendTool(int gx, int gz, ToolId tool, uint8_t rot, uint8_t colorIdx) {
    if (pvpAliveState != 0 || pvpMatchEnded) return;
    if (role == ROLE_CLIENT_HTTP) {
      if (pendingActionCount < 32) {
        HttpAction& a = pendingActions[pendingActionCount++];
        a.kind = 1;
        a.gx = (int16_t)gx;
        a.gz = (int16_t)gz;
        a.toolId = (uint8_t)tool;
        a.rot = rot & 3;
        a.colorIdx = colorIdx % 6;
      }
      return;
    }
    if (!connected && role != ROLE_HOST_LAN) return;
    CpxPacket p{};
    p.type = PKT_TOOL;
    p.platform = localPlatform;
    p.slot = localSlot;
    p.a = (uint8_t)tool;
    p.b = rot & 3;
    p.c = colorIdx % 6;
    p.gx = (int16_t)gx;
    p.gz = (int16_t)gz;
    if (role == ROLE_HOST_LAN) broadcastToAllHostPeers(p);
    else if (role == ROLE_CLIENT_TCP) sendRawPktToSock(clientSock, p);
  }

  void sendDemolish(int gx, int gz) {
    if (pvpAliveState != 0 || pvpMatchEnded) return;
    if (role == ROLE_CLIENT_HTTP) {
      if (pendingActionCount < 32) {
        HttpAction& a = pendingActions[pendingActionCount++];
        a.kind = 2;
        a.gx = (int16_t)gx;
        a.gz = (int16_t)gz;
      }
      return;
    }
    if (!connected && role != ROLE_HOST_LAN) return;
    CpxPacket p{};
    p.type = PKT_DEMOLISH;
    p.platform = localPlatform;
    p.slot = localSlot;
    p.gx = (int16_t)gx;
    p.gz = (int16_t)gz;
    if (role == ROLE_HOST_LAN) broadcastToAllHostPeers(p);
    else if (role == ROLE_CLIENT_TCP) sendRawPktToSock(clientSock, p);
  }

  void hostCheckMatchState(KingdomWorld& world, uint8_t localColor, char* outNotice = nullptr, size_t noticeLen = 0) {
    if (role != ROLE_HOST_LAN || world.gameMode != MODE_COMBAT || pvpMatchEnded) return;

    if (pvpAliveState == 1) {
      int tcs = world.countTownCentersFor(localSlot, localColor, true);
      pvpTownCenters = tcs;
      if (tcs <= 0) {
        pvpAliveState = 2;
        pvpHp = 0;
        pvpRespawnSec = 0.0f;
        pvpForceExitKing = true;
        if (outNotice) std::snprintf(outNotice, noticeLen, "SIN CENTROS URBANOS - ESPECTADOR");
      }
    }

    int total = 1;
    int eliminated = (pvpAliveState == 2) ? 1 : 0;
    int survivors = (pvpAliveState != 2) ? 1 : 0;
    uint8_t winSlot = (pvpAliveState != 2) ? localSlot : 0;
    uint8_t winCol = (pvpAliveState != 2) ? localColor : 0;
    char winName[16]{};
    if (pvpAliveState != 2) std::snprintf(winName, sizeof(winName), "%s", localName);

    for (int i = 0; i < MAX_PEERS; ++i) {
      HostSlot& hs = hostSlots[i];
      if (hs.sock < 0) continue;
      ++total;
      if (hs.aliveState == 1) {
        if (world.countTownCentersFor(hs.slotId, hs.colorIdx, true) <= 0) {
          hs.aliveState = 2;
          hs.hp = 0;
          hs.respawnTimer = 0.0f;
          hs.isKing = false;
          PeerMarker* pm = findOrAllocPeer(hs.slotId, hs.platform, hs.name);
          pm->aliveState = 2;
          pm->hp = 0;
          pm->isKing = false;
          pm->respawnSec = 0;
        }
      }
      if (hs.aliveState == 2) {
        ++eliminated;
      } else {
        ++survivors;
        winSlot = hs.slotId;
        winCol = hs.colorIdx;
        std::snprintf(winName, sizeof(winName), "%s", hs.name);
      }
    }

    pvpTotalPlayers = total;
    pvpSurvivors = survivors;

    if (total >= 2 && eliminated >= 1 && survivors == 1) {
      pvpMatchEnded = true;
      pvpWinnerSlot = winSlot;
      pvpWinnerColor = winCol;
      std::snprintf(pvpWinnerName, sizeof(pvpWinnerName), "%s", winName);
      pvpYouWon = (winSlot == localSlot);

      CpxPacket mp{};
      mp.type = PKT_MATCH_END;
      mp.platform = localPlatform;
      mp.slot = winSlot;
      mp.a = winSlot;
      mp.b = winCol;
      mp.c = 1;
      mp.extra = (uint16_t)total;
      std::snprintf(mp.name, sizeof(mp.name), "%s", winName);
      std::snprintf(mp.roomCode, sizeof(mp.roomCode), "%s", roomCode);
      broadcastToAllHostPeers(mp);
    }
  }

  void hostBroadcastPeerPvpCursor(const HostSlot& hs) {
    CpxPacket cp{};
    cp.type = PKT_CURSOR;
    cp.platform = hs.platform;
    cp.slot = hs.slotId;
    cp.a = hs.colorIdx % 6;
    cp.b = (hs.isKing && hs.aliveState == 0) ? 1 : 0;
    cp.c = (uint8_t)(hs.aliveState & 3);
    cp.gx = (int16_t)std::clamp((int)std::round(hs.x * 16.0f), 0, 32000);
    cp.gz = (int16_t)std::clamp((int)std::round(hs.z * 16.0f), 0, 32000);
    cp.hq = (int16_t)hs.hp;
    cp.extra = (uint16_t)std::max(0, (int)std::ceil(hs.respawnTimer));
    std::snprintf(cp.name, sizeof(cp.name), "%s", hs.name);
    broadcastToAllHostPeers(cp);
  }

  void hostProcessPvpHit(KingdomWorld& world, uint8_t localColor, float localX, float localZ,
                         bool localKing, uint8_t attackerSlot, const char* attackerName,
                         uint8_t attackerPlat, uint8_t attackerColor,
                         uint8_t targetSlot, uint8_t dmgRaw, char* outNotice = nullptr, size_t noticeLen = 0) {
    if (role != ROLE_HOST_LAN || world.gameMode != MODE_COMBAT || pvpMatchEnded) return;
    if (activeRealPeerCount() < 1) return;
    if (attackerSlot == targetSlot) return;

    float attX = localX, attZ = localZ;
    bool attValid = false;
    if (attackerSlot == localSlot) {
      attValid = (pvpAliveState == 0 && localKing);
    } else {
      for (int i = 0; i < MAX_PEERS; ++i) {
        if (hostSlots[i].sock >= 0 && hostSlots[i].slotId == attackerSlot) {
          attValid = (hostSlots[i].aliveState == 0 && hostSlots[i].isKing);
          attX = hostSlots[i].x;
          attZ = hostSlots[i].z;
          break;
        }
      }
    }
    if (!attValid) return;

    int dmg = std::clamp((int)dmgRaw, 10, 50);

    if (targetSlot == localSlot) {
      if (pvpAliveState != 0 || !localKing || hostLocalHitCooldown > 0.0f) return;
      if (std::hypot(localX - attX, localZ - attZ) > 5.5f) return;
      hostLocalHitCooldown = 0.28f;
      pvpHp = std::max(0, pvpHp - dmg);
      CpxPacket hpkt{};
      hpkt.type = PKT_PVP_HIT;
      hpkt.platform = attackerPlat;
      hpkt.slot = attackerSlot;
      hpkt.a = localSlot;
      hpkt.b = (uint8_t)dmg;
      hpkt.c = attackerColor % 6;
      hpkt.hq = (int16_t)pvpHp;
      std::snprintf(hpkt.name, sizeof(hpkt.name), "%s", attackerName);
      broadcastToAllHostPeers(hpkt);
      if (pvpHp <= 0) {
        pvpAliveState = 1;
        pvpRespawnSec = 30.0f;
        pvpForceExitKing = true;
        if (outNotice) std::snprintf(outNotice, noticeLen, "CAISTE EN DUELO! 30S REAPARECER");
        hostCheckMatchState(world, localColor, outNotice, noticeLen);
      } else if (outNotice) {
        std::snprintf(outNotice, noticeLen, "%s TE GOLPEO (-%d HP)", attackerName, dmg);
      }
      return;
    }

    for (int i = 0; i < MAX_PEERS; ++i) {
      HostSlot& tgt = hostSlots[i];
      if (tgt.sock < 0 || tgt.slotId != targetSlot) continue;
      if (tgt.aliveState != 0 || !tgt.isKing || tgt.hitCooldown > 0.0f) return;
      if (std::hypot(tgt.x - attX, tgt.z - attZ) > 5.5f) return;
      tgt.hitCooldown = 0.28f;
      tgt.hp = (uint8_t)std::max(0, (int)tgt.hp - dmg);

      PeerMarker* pm = findOrAllocPeer(tgt.slotId, tgt.platform, tgt.name);
      pm->hp = tgt.hp;

      CpxPacket hpkt{};
      hpkt.type = PKT_PVP_HIT;
      hpkt.platform = attackerPlat;
      hpkt.slot = attackerSlot;
      hpkt.a = tgt.slotId;
      hpkt.b = (uint8_t)dmg;
      hpkt.c = attackerColor % 6;
      hpkt.hq = (int16_t)tgt.hp;
      std::snprintf(hpkt.name, sizeof(hpkt.name), "%s", attackerName);
      broadcastToAllHostPeers(hpkt);

      if (tgt.hp == 0) {
        tgt.aliveState = 1;
        tgt.respawnTimer = 30.0f;
        tgt.isKing = false;
        pm->aliveState = 1;
        pm->isKing = false;
        pm->respawnSec = 30;
        if (outNotice) std::snprintf(outNotice, noticeLen, "REY %s DERROTADO!", tgt.name);
        hostBroadcastPeerPvpCursor(tgt);
        hostCheckMatchState(world, localColor, outNotice, noticeLen);
      }
      return;
    }
  }

  void hostTriggerRematch(KingdomWorld& world, uint8_t localColor) {
    if (role != ROLE_HOST_LAN) return;
    resetPvpLocalState();
    int rx = 192, rz = 192;
    if (world.findFirstTownCenterFor(localSlot, localColor, true, rx, rz)) {
      pvpRespawnX = (float)rx;
      pvpRespawnZ = std::min((float)(WORLD_SIZE - 2), (float)rz + 2.0f);
      pvpRespawnTeleportPending = true;
    }
    for (int i = 0; i < MAX_PEERS; ++i) {
      HostSlot& hs = hostSlots[i];
      if (hs.sock < 0) continue;
      if (world.findFirstTownCenterFor(hs.slotId, hs.colorIdx, true, rx, rz)) {
        hs.x = (float)rx;
        hs.z = std::min((float)(WORLD_SIZE - 2), (float)rz + 2.0f);
      }
      hostBroadcastPeerPvpCursor(hs);
    }
    CpxPacket mp{};
    mp.type = PKT_MATCH_END;
    mp.platform = localPlatform;
    mp.slot = localSlot;
    mp.c = 0;
    std::snprintf(mp.roomCode, sizeof(mp.roomCode), "%s", roomCode);
    broadcastToAllHostPeers(mp);
  }

  void sendPvpHit(uint8_t targetSlot, uint8_t dmg, KingdomWorld& world, uint8_t localColor,
                  float localX, float localZ, bool localKing, char* outNotice = nullptr, size_t noticeLen = 0) {
    if (!isRealMultiplayer() || world.gameMode != MODE_COMBAT || pvpAliveState != 0 || pvpMatchEnded) return;
    if (role == ROLE_CLIENT_HTTP) {
      if (pendingActionCount < 32) {
        HttpAction& a = pendingActions[pendingActionCount++];
        a.kind = 3;
        a.gx = (int16_t)targetSlot;
        a.toolId = dmg;
      }
      return;
    }
    if (role == ROLE_HOST_LAN) {
      hostProcessPvpHit(world, localColor, localX, localZ, localKing, localSlot, localName,
                        localPlatform, localColor, targetSlot, dmg, outNotice, noticeLen);
      return;
    }
    if (role == ROLE_CLIENT_TCP && connected) {
      CpxPacket p{};
      p.type = PKT_PVP_HIT;
      p.platform = localPlatform;
      p.slot = localSlot;
      p.a = targetSlot;
      p.b = dmg;
      p.c = localColor % 6;
      std::snprintf(p.name, sizeof(p.name), "%s", localName);
      sendRawPktToSock(clientSock, p);
    }
  }

  void sendSelfDead(KingdomWorld& world, uint8_t localColor, char* outNotice = nullptr, size_t noticeLen = 0) {
    if (!isRealMultiplayer() || world.gameMode != MODE_COMBAT || pvpAliveState != 0 || pvpMatchEnded) return;
    if (role == ROLE_CLIENT_HTTP) {
      if (pendingActionCount < 32) {
        HttpAction& a = pendingActions[pendingActionCount++];
        a.kind = 4;
      }
      pvpForceExitKing = true;
      return;
    }
    if (role == ROLE_HOST_LAN) {
      pvpHp = 0;
      pvpAliveState = 1;
      pvpRespawnSec = 30.0f;
      pvpForceExitKing = true;
      hostCheckMatchState(world, localColor, outNotice, noticeLen);
      return;
    }
    if (role == ROLE_CLIENT_TCP && connected) {
      pvpForceExitKing = true;
      CpxPacket p{};
      p.type = PKT_PVP_HIT;
      p.platform = localPlatform;
      p.slot = localSlot;
      p.extra = 999;
      sendRawPktToSock(clientSock, p);
    }
  }

  void sendRematch(KingdomWorld& world, uint8_t localColor) {
    if (role == ROLE_CLIENT_HTTP) {
      if (pendingActionCount < 32) {
        HttpAction& a = pendingActions[pendingActionCount++];
        a.kind = 5;
      }
      return;
    }
    if (role == ROLE_HOST_LAN) {
      hostTriggerRematch(world, localColor);
      return;
    }
    if (role == ROLE_CLIENT_TCP && connected) {
      CpxPacket p{};
      p.type = PKT_MATCH_END;
      p.platform = localPlatform;
      p.slot = localSlot;
      p.c = 0;
      sendRawPktToSock(clientSock, p);
    }
  }

  void sendGameMode(GameMode gm) {
    if (role == ROLE_CLIENT_HTTP) {
      if (pendingActionCount < 32) {
        HttpAction& a = pendingActions[pendingActionCount++];
        a.kind = 6;
        a.toolId = (gm == MODE_COMBAT) ? 1 : 0;
      }
    }
  }

  void sendCursor(float x, float z, uint8_t colorIdx, bool kingMode,
                  bool mounted = false, bool swinging = false) {
    if (role != ROLE_HOST_LAN && role != ROLE_CLIENT_TCP) return;
    if (!connected) return;
    uint8_t flags = (uint8_t)((pvpAliveState & 3) | (swinging ? 4 : 0) | (mounted ? 8 : 0));
    CpxPacket p{};
    p.type = PKT_CURSOR;
    p.platform = localPlatform;
    p.slot = localSlot;
    p.a = colorIdx % 6;
    p.b = (kingMode && pvpAliveState == 0) ? 1 : 0;
    p.c = flags;
    p.gx = (int16_t)std::clamp((int)std::round(x * 16.0f), 0, 32000);
    p.gz = (int16_t)std::clamp((int)std::round(z * 16.0f), 0, 32000);
    p.hq = (int16_t)std::clamp(pvpHp, 0, 100);
    p.extra = (uint16_t)std::max(0, (int)std::ceil(pvpRespawnSec));
    std::snprintf(p.name, sizeof(p.name), "%s", localName);
    if (role == ROLE_HOST_LAN) broadcastToAllHostPeers(p);
    else sendRawPktToSock(clientSock, p);
  }

  bool beginHttpRequest(HttpOp op, const KingdomWorld& world, float localX, float localZ, uint8_t localColor,
                        bool localKing, bool localMounted = false, float localYaw = 0.0f, bool localSwinging = false) {
    char ipStr[32];
    std::snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u",
                  targetIp[0], targetIp[1], targetIp[2], targetIp[3]);

    sockClose(httpSock);
    httpSock = sockCreateTcp();
    if (httpSock < 0) return false;
    sockSetNonBlocking(httpSock);

    int rc = sockConnectIpPort(httpSock, ipStr, HTTP_PORT);
    httpOp = op;
    httpOpTimer = 0.0f;
    httpRxLen = 0;

    if (rc >= 0) {
      sendHttpPayload(op, world, localX, localZ, localColor, localKing, localMounted, localYaw, localSwinging);
      httpPhase = HTTP_WAIT_RESP;
    } else {
      httpPhase = HTTP_CONNECTING;
    }
    return true;
  }

  bool sendHttpPayload(HttpOp op, const KingdomWorld& world, float localX, float localZ, uint8_t localColor,
                       bool localKing, bool localMounted = false, float localYaw = 0.0f, bool localSwinging = false) {
    if (httpSock < 0) return false;
    char req[2048];
    char body[1280];
    char ipStr[32];
    std::snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u",
                  targetIp[0], targetIp[1], targetIp[2], targetIp[3]);

    int hdrLen = 0;
    if (op == OP_JOIN) {
      int bLen = std::snprintf(body, sizeof(body), "%s|%s|%s|%u|%s|%u",
                               roomCode, playerId, platformTag(localPlatform),
                               (unsigned)(localColor % 6), localName, (unsigned)world.seed);
      hdrLen = std::snprintf(req, sizeof(req),
                             "POST /api/crossplay/join?fmt=txt HTTP/1.1\r\n"
                             "Host: %s:%u\r\n"
                             "Content-Type: text/plain\r\n"
                             "Content-Length: %d\r\n"
                             "Connection: close\r\n\r\n%s",
                             ipStr, (unsigned)HTTP_PORT, bLen, body);
    } else if (op == OP_PUSH) {
      int off = std::snprintf(body, sizeof(body),
                              "HEAD|%s|%s|%s|%u|%s\n"
                              "CUR|%.2f|%.2f|%d|%u|%d|%.2f|%d\n",
                              roomCode, playerId, platformTag(localPlatform),
                              (unsigned)(localColor % 6), localName,
                              localX, localZ, (localKing && pvpAliveState == 0) ? 1 : 0,
                              (unsigned)(localColor % 6), localMounted ? 1 : 0, localYaw,
                              localSwinging ? 1 : 0);
      for (int i = 0; i < pendingActionCount && off < (int)sizeof(body) - 48; ++i) {
        const HttpAction& a = pendingActions[i];
        if (a.kind == 1) {
          off += std::snprintf(body + off, sizeof(body) - off, "TOOL|%d|%d|%u|%u|%u\n",
                               (int)a.gx, (int)a.gz, (unsigned)a.toolId, (unsigned)a.rot, (unsigned)a.colorIdx);
        } else if (a.kind == 2) {
          off += std::snprintf(body + off, sizeof(body) - off, "DEMO|%d|%d\n",
                               (int)a.gx, (int)a.gz);
        } else if (a.kind == 3) {
          off += std::snprintf(body + off, sizeof(body) - off, "HIT|%d|%u\n",
                               (int)a.gx, (unsigned)a.toolId);
        } else if (a.kind == 4) {
          off += std::snprintf(body + off, sizeof(body) - off, "SELFDEAD\n");
        } else if (a.kind == 5) {
          off += std::snprintf(body + off, sizeof(body) - off, "REMATCH\n");
        } else if (a.kind == 6) {
          off += std::snprintf(body + off, sizeof(body) - off, "GMODE|%u\n", (unsigned)a.toolId);
        }
      }
      pendingActionCount = 0;
      hdrLen = std::snprintf(req, sizeof(req),
                             "POST /api/crossplay/push?fmt=txt HTTP/1.1\r\n"
                             "Host: %s:%u\r\n"
                             "Content-Type: text/plain\r\n"
                             "Content-Length: %d\r\n"
                             "Connection: close\r\n\r\n%s",
                             ipStr, (unsigned)HTTP_PORT, off, body);
    } else {
      hdrLen = std::snprintf(req, sizeof(req),
                             "GET /api/crossplay/poll?room=%s&playerId=%s&since=%d&fmt=txt HTTP/1.1\r\n"
                             "Host: %s:%u\r\n"
                             "Connection: close\r\n\r\n",
                             roomCode, playerId, httpLastSeq, ipStr, (unsigned)HTTP_PORT);
    }

    int sent = sockSend(httpSock, req, hdrLen);
    return sent > 0;
  }

  bool parseHttpResponse(KingdomWorld& world, uint8_t localColor, char* outNotice, size_t noticeLen) {
    httpRx[std::min(httpRxLen, (int)sizeof(httpRx) - 1)] = '\0';
    const char* body = std::strstr(httpRx, "\r\n\r\n");
    if (!body) return false;
    body += 4;

    bool changedTerrain = false;
    bool refreshedRoster = false;
    char line[256];
    const char* cur = body;
    while (*cur) {
      const char* nl = std::strchr(cur, '\n');
      size_t len = nl ? (size_t)(nl - cur) : std::strlen(cur);
      if (len >= sizeof(line)) len = sizeof(line) - 1;
      std::memcpy(line, cur, len);
      line[len] = '\0';
      if (len > 0 && line[len - 1] == '\r') line[len - 1] = '\0';

      if (line[0] == 'O' && line[1] == 'K' && line[2] == '|') {
        // OK|room|seq|seed|slot|playerId
        char rBuf[16]{};
        int seq = 0;
        unsigned seed = world.seed;
        int rSlot = 0;
        if (std::sscanf(line + 3, "%15[^|]|%d|%u|%d", rBuf, &seq, &seed, &rSlot) >= 2) {
          httpLastSeq = seq;
          if (rSlot > 0 && rSlot < 250) localSlot = (uint8_t)rSlot;
          if (!httpJoined) {
            httpJoined = true;
            connected = true;
            connecting = false;
            if (seed != 0 && seed != world.seed) {
              world.generateNaturalWorld((uint32_t)seed);
              changedTerrain = true;
            }
            std::snprintf(statusMsg, sizeof(statusMsg), "ONLINE %s (%s)", roomCode, platformTag(localPlatform));
            if (outNotice) std::snprintf(outNotice, noticeLen, "CONECTADO A SALA WEB %s", roomCode);
          }
        }
      } else if (line[0] == 'S' && line[1] == '|') {
        int seq = std::atoi(line + 2);
        if (seq > httpLastSeq) httpLastSeq = seq;
        if (!refreshedRoster) {
          clearPeers();
          refreshedRoster = true;
        }
      } else if (line[0] == 'G' && line[1] == 'M' && line[2] == '|') {
        int gm = std::atoi(line + 3);
        GameMode targetGm = (gm == 1) ? MODE_COMBAT : MODE_PEACEFUL;
        if (world.gameMode != targetGm) {
          world.setGameMode(targetGm);
          if (targetGm == MODE_PEACEFUL) resetPvpLocalState();
        }
      } else if (line[0] == 'M' && line[1] == 'Y' && line[2] == '|') {
        // MY|hp|aliveState|respawnSec|tcCount
        int hp = 100, aSt = 0, rSec = 0, tc = 0;
        if (std::sscanf(line + 3, "%d|%d|%d|%d", &hp, &aSt, &rSec, &tc) >= 3) {
          uint8_t prevSt = pvpAliveState;
          pvpHp = std::clamp(hp, 0, 100);
          pvpAliveState = (uint8_t)std::clamp(aSt, 0, 2);
          pvpRespawnSec = (float)std::max(0, rSec);
          pvpTownCenters = std::max(0, tc);
          if (prevSt == 0 && pvpAliveState != 0) {
            pvpForceExitKing = true;
            if (outNotice) {
              std::snprintf(outNotice, noticeLen, pvpAliveState == 2 ? "SIN CENTROS URBANOS - ESPECTADOR" : "CAISTE! REAPARECIENDO EN 30S");
            }
          } else if (prevSt == 1 && pvpAliveState == 0) {
            int rx = 192, rz = 192;
            if (world.findFirstTownCenterFor(localSlot, localColor, true, rx, rz)) {
              pvpRespawnX = (float)rx;
              pvpRespawnZ = std::min((float)(WORLD_SIZE - 2), (float)rz + 2.0f);
              pvpRespawnTeleportPending = true;
            }
            if (outNotice) std::snprintf(outNotice, noticeLen, "REY REAPARECIO EN CENTRO URBANO!");
          }
        }
      } else if (line[0] == 'M' && line[1] == '|') {
        // M|ended|winnerSlot|winnerColor|totalPlayers|winnerName
        int ended = 0, wSlot = 0, wCol = 0, tot = 1;
        char wName[16]{};
        if (std::sscanf(line + 2, "%d|%d|%d|%d|%15[^\n]", &ended, &wSlot, &wCol, &tot, wName) >= 4) {
          pvpTotalPlayers = std::max(1, tot);
          bool wasEnded = pvpMatchEnded;
          pvpMatchEnded = (ended != 0);
          pvpWinnerSlot = (uint8_t)wSlot;
          pvpWinnerColor = (uint8_t)(wCol % 6);
          std::snprintf(pvpWinnerName, sizeof(pvpWinnerName), "%s", wName);
          pvpYouWon = (pvpMatchEnded && pvpWinnerSlot == localSlot);
          if (wasEnded && !pvpMatchEnded) {
            resetPvpLocalState();
            if (outNotice) std::snprintf(outNotice, noticeLen, "NUEVA REVANCHA INICIADA!");
          }
        }
      } else if (line[0] == 'P' && line[1] == '|') {
        // P|slot|platform|colorIdx|king|x|z|name
        int slot = 0, plat = 0, cIdx = 0, isK = 0;
        float px = 192.0f, pz = 192.0f;
        char pname[16]{};
        if (std::sscanf(line + 2, "%d|%d|%d|%d|%f|%f|%15[^\n]",
                        &slot, &plat, &cIdx, &isK, &px, &pz, pname) >= 6) {
          PeerMarker* pm = findOrAllocPeer((uint8_t)slot, (uint8_t)plat, pname);
          pm->colorIdx = (uint8_t)(cIdx % 6);
          pm->isKing = (isK != 0);
          float md = std::hypot(px - pm->x, pz - pm->z);
          if (md > 0.02f) {
            pm->yaw = std::atan2(px - pm->x, pz - pm->z);
            pm->walkPhase += md * 2.2f;
          }
          pm->x = px;
          pm->z = pz;
        }
      } else if (line[0] == 'Q' && line[1] == '|') {
        // Q|slot|hp|aliveState|respawnSec|mounted|swing
        int slot = 0, hp = 100, aSt = 0, rSec = 0, mnt = 0, sw = 0;
        if (std::sscanf(line + 2, "%d|%d|%d|%d|%d|%d", &slot, &hp, &aSt, &rSec, &mnt, &sw) >= 5) {
          PeerMarker* pm = findOrAllocPeer((uint8_t)slot, PLAT_WEB, nullptr);
          pm->hp = (uint8_t)std::clamp(hp, 0, 100);
          pm->aliveState = (uint8_t)std::clamp(aSt, 0, 2);
          pm->respawnSec = (uint8_t)std::clamp(rSec, 0, 255);
          pm->mounted = (mnt != 0);
          if (sw != 0 && pm->swingTimer <= 0.05f) pm->swingTimer = 0.28f;
          if (pm->aliveState != 0) pm->isKing = false;
        }
      } else if (line[0] == 'W' && line[1] == '|') {
        // W|gx|gz|toolId|elev
        int gx = 0, gz = 0, tid = 0, elev = 1;
        if (std::sscanf(line + 2, "%d|%d|%d|%d", &gx, &gz, &tid, &elev) >= 3) {
          if (world.inBounds(gx, gz)) {
            int id = KingdomWorld::idx(gx, gz);
            world.tileType[id] = (uint8_t)std::clamp(tid, 0, (int)TILE_WATER);
            world.setHeight(gx, gz, (float)elev * 0.25f);
            changedTerrain = true;
          }
        }
      } else if (line[0] == 'O' && line[1] == '|') {
        // O|gx|gz|toolId|rot|colorIdx
        int gx = 0, gz = 0, tid = 8, rot = 0, cIdx = 0;
        if (std::sscanf(line + 2, "%d|%d|%d|%d|%d", &gx, &gz, &tid, &rot, &cIdx) >= 5) {
          world.applyToolAt(gx, gz, (ToolId)(tid % TOOL_COUNT), (uint8_t)(rot & 3), (uint8_t)(cIdx % 6), nullptr, 0);
        }
      } else if (line[0] == 'E' && line[1] == '|') {
        // E|seq|kind|gx|gz|toolId|rot|colorIdx|elev
        int seq = 0, gx = 0, gz = 0, tid = 0, rot = 0, cIdx = 0, elev = 0;
        char kind = 'T';
        if (std::sscanf(line + 2, "%d|%c|%d|%d|%d|%d|%d|%d",
                        &seq, &kind, &gx, &gz, &tid, &rot, &cIdx, &elev) >= 4) {
          if (seq > httpLastSeq) httpLastSeq = seq;
          if (kind == 'T') {
            ToolId tool = (ToolId)(tid % TOOL_COUNT);
            bool founded = false;
            world.applyToolAt(gx, gz, tool, (uint8_t)(rot & 3), (uint8_t)(cIdx % 6), &founded, 0);
            if (tool <= TOOL_ELEV_DOWN) changedTerrain = true;
            if (founded && outNotice && !world.cities.empty()) {
              std::snprintf(outNotice, noticeLen, "ALIADO FUNDO %s", world.cities.back().name);
            }
          } else if (kind == 'W') {
            if (world.inBounds(gx, gz)) {
              int id = KingdomWorld::idx(gx, gz);
              world.tileType[id] = (uint8_t)std::clamp(tid, 0, (int)TILE_WATER);
              world.setHeight(gx, gz, (float)elev * 0.25f);
              changedTerrain = true;
            }
          } else if (kind == 'D' || kind == 'R') {
            world.demolishAt(gx, gz);
          } else if (kind == 'C') {
            world.clearPlacedObjects();
          }
        }
      }

      if (!nl) break;
      cur = nl + 1;
    }
    return changedTerrain;
  }

  // Unified per-frame update across Vita, 3DS, and Wii U
  bool update(float dt, KingdomWorld& world, float localX, float localZ, uint8_t localColor, bool localKing,
              bool& outWorldReset, char* outNotice, size_t noticeLen,
              bool localMounted = false, float localYaw = 0.0f, bool localSwinging = false) {
    outWorldReset = false;
    bool changedTerrain = false;

    for (int i = 0; i < MAX_PEERS; ++i) {
      if (peers[i].active) {
        if (peers[i].swingTimer > 0.0f) {
          peers[i].swingTimer = std::max(0.0f, peers[i].swingTimer - dt);
        }
        peers[i].idleTimer += dt;
        if (role != ROLE_OFFLINE && peers[i].idleTimer > 24.0f) {
          peers[i] = PeerMarker{};
        }
      }
    }

    // -------------------- MODE 1: LAN MULTI-PEER HOST (port 19450) --------------------
    if (role == ROLE_HOST_LAN && listenSock >= 0) {
      if (hostLocalHitCooldown > 0.0f) hostLocalHitCooldown = std::max(0.0f, hostLocalHitCooldown - dt);

      // Accept incoming PS Vita / 3DS / Wii U players
#if defined(__vita__)
      SceNetSockaddrIn cliAddr{};
      unsigned int cliLen = (unsigned int)sizeof(cliAddr);
      int ns = sceNetAccept(listenSock, (SceNetSockaddr*)&cliAddr, &cliLen);
#else
      struct sockaddr_in cliAddr{};
      socklen_t cliLen = (socklen_t)sizeof(cliAddr);
      int ns = ::accept(listenSock, (struct sockaddr*)&cliAddr, &cliLen);
#endif
      if (ns >= 0) {
        int freeIdx = -1;
        for (int i = 0; i < MAX_PEERS; ++i) {
          if (hostSlots[i].sock < 0) { freeIdx = i; break; }
        }
        if (freeIdx < 0) {
          sockClose(ns);
        } else {
          sockSetNonBlocking(ns);
          hostSlots[freeIdx] = HostSlot{};
          hostSlots[freeIdx].sock = ns;
          hostSlots[freeIdx].slotId = (uint8_t)(freeIdx + 1);
          hostSlots[freeIdx].syncActive = true;
          hostSlots[freeIdx].syncCursor = 0;

          CpxPacket initPkt{};
          initPkt.type = PKT_WORLD_INIT;
          initPkt.platform = localPlatform;
          initPkt.slot = hostSlots[freeIdx].slotId;
          initPkt.seed = world.seed;
          std::snprintf(initPkt.roomCode, sizeof(initPkt.roomCode), "%s", roomCode);
          sendRawPktToSock(ns, initPkt);

          CpxPacket helloPkt{};
          helloPkt.type = PKT_JOIN;
          helloPkt.platform = localPlatform;
          helloPkt.slot = localSlot;
          helloPkt.a = localColor % 6;
          helloPkt.b = (localKing && pvpAliveState == 0) ? 1 : 0;
          helloPkt.gx = (int16_t)std::clamp((int)std::round(localX), 0, WORLD_SIZE - 1);
          helloPkt.gz = (int16_t)std::clamp((int)std::round(localZ), 0, WORLD_SIZE - 1);
          std::snprintf(helloPkt.name, sizeof(helloPkt.name), "%s", localName);
          std::snprintf(helloPkt.roomCode, sizeof(helloPkt.roomCode), "%s", roomCode);
          sendRawPktToSock(ns, helloPkt);

          if (outNotice) std::snprintf(outNotice, noticeLen, "JUGADOR CONECTADO A TU SALA");
        }
      }

      // Host PvP 30s respawn timer + Town Center checks
      if (world.gameMode == MODE_COMBAT && !pvpMatchEnded) {
        if (pvpAliveState == 1) {
          pvpRespawnSec = std::max(0.0f, pvpRespawnSec - dt);
          if (pvpRespawnSec <= 0.0f) {
            int rx = 192, rz = 192;
            if (world.findFirstTownCenterFor(localSlot, localColor, true, rx, rz)) {
              pvpAliveState = 0;
              pvpHp = 100;
              pvpRespawnX = (float)rx;
              pvpRespawnZ = std::min((float)(WORLD_SIZE - 2), (float)rz + 2.0f);
              pvpRespawnTeleportPending = true;
              if (outNotice) std::snprintf(outNotice, noticeLen, "REY REAPARECIO EN CENTRO URBANO!");
            } else {
              pvpAliveState = 2;
              pvpHp = 0;
              pvpForceExitKing = true;
            }
          }
          hostCheckMatchState(world, localColor, outNotice, noticeLen);
        }
      }

      // Progressive world snapshot burst + RX + PvP tick per connected slot
      for (int i = 0; i < MAX_PEERS; ++i) {
        HostSlot& hs = hostSlots[i];
        if (hs.sock < 0) continue;

        if (hs.hitCooldown > 0.0f) hs.hitCooldown = std::max(0.0f, hs.hitCooldown - dt);
        if (world.gameMode == MODE_COMBAT && !pvpMatchEnded && hs.aliveState == 1) {
          hs.respawnTimer = std::max(0.0f, hs.respawnTimer - dt);
          uint8_t curS = (uint8_t)std::max(0, (int)std::ceil(hs.respawnTimer));
          if (hs.respawnTimer <= 0.0f) {
            int rx = 192, rz = 192;
            if (world.findFirstTownCenterFor(hs.slotId, hs.colorIdx, true, rx, rz)) {
              hs.aliveState = 0;
              hs.hp = 100;
              hs.isKing = true;
              hs.x = (float)rx;
              hs.z = std::min((float)(WORLD_SIZE - 2), (float)rz + 2.0f);
              PeerMarker* pm = findOrAllocPeer(hs.slotId, hs.platform, hs.name);
              pm->aliveState = 0;
              pm->hp = 100;
              pm->isKing = true;
              pm->x = hs.x;
              pm->z = hs.z;
              pm->respawnSec = 0;
              hostBroadcastPeerPvpCursor(hs);
            } else {
              hostCheckMatchState(world, localColor, outNotice, noticeLen);
            }
          } else if (curS != hs.prevSentSec) {
            hs.prevSentSec = curS;
            PeerMarker* pm = findOrAllocPeer(hs.slotId, hs.platform, hs.name);
            pm->respawnSec = curS;
            hostBroadcastPeerPvpCursor(hs);
          }
        }

        if (hs.syncActive) {
          int sentCount = 0;
          const int totalTiles = WORLD_SIZE * WORLD_SIZE;
          while (hs.syncCursor < totalTiles && sentCount < 32) {
            int id = hs.syncCursor++;
            if (world.objKind[id] != OBJ_NONE && world.objKind[id] < OBJ_WILD_PINE) {
              CpxPacket sp{};
              sp.type = PKT_SET_TILE_RAW;
              sp.platform = localPlatform;
              sp.slot = world.objOwnerSlot[id];
              sp.a = world.objKind[id];
              sp.b = world.objRot[id];
              sp.c = world.objColor[id];
              sp.gx = (int16_t)(id % WORLD_SIZE);
              sp.gz = (int16_t)(id / WORLD_SIZE);
              sp.hq = world.heightQ[id];
              sp.extra = world.tileType[id];
              if (!sendRawPktToSock(hs.sock, sp)) {
                --hs.syncCursor;
                break;
              }
              ++sentCount;
            }
          }
          if (hs.syncCursor >= totalTiles) hs.syncActive = false;
        }

        int space = (int)sizeof(hs.rxBuf) - hs.rxLen;
        if (space > 0) {
          int n = sockRecv(hs.sock, hs.rxBuf + hs.rxLen, space);
          if (n > 0) {
            hs.rxLen += n;
          } else if (n == 0) {
            uint8_t leftSlot = hs.slotId;
            sockClose(hs.sock);
            hs = HostSlot{};
            removePeerBySlot(leftSlot);
            CpxPacket lp{};
            lp.type = PKT_PEER_LEFT;
            lp.slot = leftSlot;
            broadcastToAllHostPeers(lp, i);
            hostCheckMatchState(world, localColor, outNotice, noticeLen);
            continue;
          }
        }

        int off = 0;
        while (hs.rxLen - off >= PKT_BYTES) {
          if (getU32LE(hs.rxBuf + off) != CPX_MAGIC) { ++off; continue; }
          CpxPacket pkt{};
          decodePacket(hs.rxBuf + off, pkt);
          off += PKT_BYTES;

          if (pkt.type == PKT_JOIN) {
            hs.platform = pkt.platform & 3;
            hs.colorIdx = pkt.a % 6;
            hs.x = (float)pkt.gx;
            hs.z = (float)pkt.gz;
            hs.isKing = (pkt.b != 0);
            std::snprintf(hs.name, sizeof(hs.name), "%s", pkt.name[0] ? pkt.name : platformTag(hs.platform));
            PeerMarker* pm = findOrAllocPeer(hs.slotId, hs.platform, hs.name);
            pm->colorIdx = hs.colorIdx;
            pm->x = hs.x;
            pm->z = hs.z;
            pm->isKing = hs.isKing;
            if (!hs.greeted) {
              hs.greeted = true;
              if (outNotice) std::snprintf(outNotice, noticeLen, "ALIADO [%s] EN LINEA", platformTag(hs.platform));
            }
            pkt.slot = hs.slotId;
            broadcastToAllHostPeers(pkt, i);
          } else if (pkt.type == PKT_TOOL) {
            if (hs.aliveState != 0 || pvpMatchEnded) continue;
            ToolId tid = (ToolId)(pkt.a % TOOL_COUNT);
            bool founded = false;
            world.applyToolAt(pkt.gx, pkt.gz, tid, pkt.b & 3, pkt.c % 6, &founded, hs.slotId);
            if (tid <= TOOL_ELEV_DOWN) changedTerrain = true;
            if (founded && outNotice && !world.cities.empty()) {
              std::snprintf(outNotice, noticeLen, "ALIADO [%s] FUNDO %s", platformTag(hs.platform), world.cities.back().name);
            }
            pkt.slot = hs.slotId;
            broadcastToAllHostPeers(pkt, i);
          } else if (pkt.type == PKT_DEMOLISH) {
            if (hs.aliveState != 0 || pvpMatchEnded) continue;
            world.demolishAt(pkt.gx, pkt.gz);
            broadcastToAllHostPeers(pkt, i);
            hostCheckMatchState(world, localColor, outNotice, noticeLen);
          } else if (pkt.type == PKT_CURSOR) {
            PeerMarker* pm = findOrAllocPeer(hs.slotId, pkt.platform, pkt.name[0] ? pkt.name : hs.name);
            hs.colorIdx = pkt.a % 6;
            hs.isKing = (pkt.b != 0) && (hs.aliveState == 0);
            float nx = (float)pkt.gx / 16.0f;
            float nz = (float)pkt.gz / 16.0f;
            float md = std::hypot(nx - hs.x, nz - hs.z);
            if (md > 0.02f) {
              pm->yaw = std::atan2(nx - hs.x, nz - hs.z);
              pm->walkPhase += md * 2.2f;
            }
            hs.x = nx;
            hs.z = nz;
            pm->colorIdx = hs.colorIdx;
            pm->isKing = hs.isKing;
            pm->mounted = (pkt.c & 8) != 0;
            if ((pkt.c & 4) != 0 && pm->swingTimer <= 0.05f) pm->swingTimer = 0.28f;
            pm->x = nx;
            pm->z = nz;
            pm->hp = hs.hp;
            pm->aliveState = hs.aliveState;
            pm->respawnSec = (uint8_t)std::max(0, (int)std::ceil(hs.respawnTimer));
            pkt.slot = hs.slotId;
            pkt.b = hs.isKing ? 1 : 0;
            pkt.c = (uint8_t)((hs.aliveState & 3) | (pkt.c & 12));
            pkt.hq = (int16_t)hs.hp;
            pkt.extra = pm->respawnSec;
            broadcastToAllHostPeers(pkt, i);
          } else if (pkt.type == PKT_PVP_HIT) {
            if (pkt.extra == 999) {
              if (hs.aliveState == 0 && world.gameMode == MODE_COMBAT && !pvpMatchEnded) {
                hs.hp = 0;
                hs.aliveState = 1;
                hs.respawnTimer = 30.0f;
                hs.isKing = false;
                PeerMarker* pm = findOrAllocPeer(hs.slotId, hs.platform, hs.name);
                pm->hp = 0;
                pm->aliveState = 1;
                pm->isKing = false;
                pm->respawnSec = 30;
                hostBroadcastPeerPvpCursor(hs);
                hostCheckMatchState(world, localColor, outNotice, noticeLen);
              }
            } else {
              hostProcessPvpHit(world, localColor, localX, localZ, localKing,
                                hs.slotId, hs.name, hs.platform, hs.colorIdx,
                                pkt.a, pkt.b, outNotice, noticeLen);
            }
          } else if (pkt.type == PKT_MATCH_END && pkt.c == 0) {
            hostTriggerRematch(world, localColor);
          }
        }
        if (off > 0) {
          if (off < hs.rxLen) std::memmove(hs.rxBuf, hs.rxBuf + off, (size_t)(hs.rxLen - off));
          hs.rxLen -= off;
        }
      }
    }

    // -------------------- MODE 2: CLIENT TCP (Console Host OR PC server.ts:19450) --------------------
    if (role == ROLE_CLIENT_TCP && clientSock >= 0) {
      if (connecting) {
        connectTimer += dt;
        CpxPacket probe{};
        probe.type = PKT_JOIN;
        probe.platform = localPlatform;
        probe.a = localColor % 6;
        probe.b = localKing ? 1 : 0;
        probe.gx = (int16_t)std::clamp((int)std::round(localX), 0, WORLD_SIZE - 1);
        probe.gz = (int16_t)std::clamp((int)std::round(localZ), 0, WORLD_SIZE - 1);
        std::snprintf(probe.name, sizeof(probe.name), "%s", localName);
        std::snprintf(probe.roomCode, sizeof(probe.roomCode), "%s", roomCode);
        if (sendRawPktToSock(clientSock, probe)) {
          connected = true;
          connecting = false;
          std::snprintf(statusMsg, sizeof(statusMsg), "ONLINE %s", roomCode);
          if (outNotice) std::snprintf(outNotice, noticeLen, "CONECTADO A SALA %s", roomCode);
        } else if (connectTimer > 5.5f) {
          closeSockets();
          role = ROLE_OFFLINE;
          std::snprintf(statusMsg, sizeof(statusMsg), "TIEMPO AGOTADO");
          if (outNotice) std::snprintf(outNotice, noticeLen, "NO SE ENCONTRO SALA EN ESA IP");
        }
      }

      if (connected) {
        int space = (int)sizeof(rxBuf) - rxLen;
        if (space > 0) {
          int n = sockRecv(clientSock, rxBuf + rxLen, space);
          if (n > 0) {
            rxLen += n;
          } else if (n == 0) {
            closeSockets();
            role = ROLE_OFFLINE;
            std::snprintf(statusMsg, sizeof(statusMsg), "SALA DESCONECTADA");
            if (outNotice) std::snprintf(outNotice, noticeLen, "CONEXION CERRADA");
          }
        }

        int off = 0;
        while (rxLen - off >= PKT_BYTES) {
          if (getU32LE(rxBuf + off) != CPX_MAGIC) { ++off; continue; }
          CpxPacket pkt{};
          decodePacket(rxBuf + off, pkt);
          off += PKT_BYTES;

          if (pkt.type == PKT_JOIN) {
            if (pkt.slot != 0 && pkt.slot == localSlot) continue;
            PeerMarker* pm = findOrAllocPeer(pkt.slot, pkt.platform, pkt.name);
            pm->colorIdx = pkt.a % 6;
            pm->x = (float)pkt.gx;
            pm->z = (float)pkt.gz;
            pm->isKing = (pkt.b != 0);
          } else if (pkt.type == PKT_WORLD_INIT) {
            if (pkt.slot != 0) localSlot = pkt.slot;
            if (pkt.seed != 0 && pkt.seed != world.seed) {
              world.generateNaturalWorld(pkt.seed);
              outWorldReset = true;
              changedTerrain = true;
            }
            if (outNotice) std::snprintf(outNotice, noticeLen, "MUNDO SINCRONIZADO (%s)", roomCode);
          } else if (pkt.type == PKT_TOOL) {
            ToolId tid = (ToolId)(pkt.a % TOOL_COUNT);
            bool founded = false;
            world.applyToolAt(pkt.gx, pkt.gz, tid, pkt.b & 3, pkt.c % 6, &founded, pkt.slot);
            if (tid <= TOOL_ELEV_DOWN) changedTerrain = true;
            if (founded && outNotice && !world.cities.empty()) {
              std::snprintf(outNotice, noticeLen, "ALIADO FUNDO %s", world.cities.back().name);
            }
          } else if (pkt.type == PKT_DEMOLISH) {
            world.demolishAt(pkt.gx, pkt.gz);
          } else if (pkt.type == PKT_CURSOR) {
            uint8_t aSt = (uint8_t)(pkt.c & 3);
            uint8_t newHp = (aSt == 0 && pkt.hq <= 0) ? 100 : (uint8_t)std::clamp((int)pkt.hq, 0, 100);
            if (pkt.slot != 0 && pkt.slot == localSlot) {
              uint8_t prevSt = pvpAliveState;
              pvpHp = newHp;
              pvpAliveState = aSt;
              pvpRespawnSec = (float)pkt.extra;
              if (prevSt == 0 && aSt != 0) {
                pvpForceExitKing = true;
                if (outNotice) {
                  std::snprintf(outNotice, noticeLen, aSt == 2 ? "SIN CENTROS URBANOS - ESPECTADOR" : "CAISTE! 30S PARA REAPARECER");
                }
              } else if (prevSt == 1 && aSt == 0) {
                pvpRespawnX = (float)pkt.gx / 16.0f;
                pvpRespawnZ = (float)pkt.gz / 16.0f;
                pvpRespawnTeleportPending = true;
                if (outNotice) std::snprintf(outNotice, noticeLen, "REY REAPARECIO EN CENTRO URBANO!");
              }
              continue;
            }
            PeerMarker* pm = findOrAllocPeer(pkt.slot, pkt.platform, pkt.name);
            pm->colorIdx = pkt.a % 6;
            pm->aliveState = aSt;
            pm->isKing = (pkt.b != 0) && (aSt == 0);
            pm->mounted = (pkt.c & 8) != 0;
            if ((pkt.c & 4) != 0 && pm->swingTimer <= 0.05f) pm->swingTimer = 0.28f;
            pm->hp = newHp;
            pm->respawnSec = (uint8_t)std::min(255, (int)pkt.extra);
            float nx = (float)pkt.gx / 16.0f;
            float nz = (float)pkt.gz / 16.0f;
            float md = std::hypot(nx - pm->x, nz - pm->z);
            if (md > 0.02f) {
              pm->yaw = std::atan2(nx - pm->x, nz - pm->z);
              pm->walkPhase += md * 2.2f;
            }
            pm->x = nx;
            pm->z = nz;
          } else if (pkt.type == PKT_PVP_HIT) {
            if (pkt.a == localSlot) {
              pvpHp = std::clamp((int)pkt.hq, 0, 100);
              if (outNotice) std::snprintf(outNotice, noticeLen, "%s TE GOLPEO (-%u HP)", pkt.name, (unsigned)pkt.b);
            } else {
              PeerMarker* pm = findOrAllocPeer(pkt.a, pkt.platform, nullptr);
              pm->hp = (uint8_t)std::clamp((int)pkt.hq, 0, 100);
            }
          } else if (pkt.type == PKT_MATCH_END) {
            if (pkt.c == 1) {
              pvpMatchEnded = true;
              pvpWinnerSlot = pkt.a;
              pvpWinnerColor = pkt.b % 6;
              pvpTotalPlayers = std::max(2, (int)pkt.extra);
              std::snprintf(pvpWinnerName, sizeof(pvpWinnerName), "%s", pkt.name);
              pvpYouWon = (pkt.a == localSlot);
            } else {
              resetPvpLocalState();
              int rx = 192, rz = 192;
              if (world.findFirstTownCenterFor(localSlot, localColor, true, rx, rz)) {
                pvpRespawnX = (float)rx;
                pvpRespawnZ = std::min((float)(WORLD_SIZE - 2), (float)rz + 2.0f);
                pvpRespawnTeleportPending = true;
              }
              if (outNotice) std::snprintf(outNotice, noticeLen, "NUEVA REVANCHA INICIADA!");
            }
          } else if (pkt.type == PKT_SET_TILE_RAW) {
            if (world.inBounds(pkt.gx, pkt.gz)) {
              int id = KingdomWorld::idx(pkt.gx, pkt.gz);
              world.tileType[id] = (uint8_t)std::clamp((int)pkt.extra, 0, (int)TILE_WATER);
              world.heightQ[id] = pkt.hq;
              if (pkt.a != OBJ_NONE && pkt.a < OBJ_WILD_PINE) {
                world.setPlacedObjectRaw(pkt.gx, pkt.gz, (ObjKind)pkt.a, pkt.b & 3, pkt.c % 6, pkt.slot);
              }
              changedTerrain = true;
            }
          } else if (pkt.type == PKT_CLEAR) {
            world.clearPlacedObjects();
          } else if (pkt.type == PKT_PEER_LEFT) {
            removePeerBySlot(pkt.slot);
          }
        }
        if (off > 0) {
          if (off < rxLen) std::memmove(rxBuf, rxBuf + off, (size_t)(rxLen - off));
          rxLen -= off;
        }
      }
    }

    // -------------------- MODE 3: CLIENT HTTP CROSSPLAY (PC server.ts:3000) --------------------
    if (role == ROLE_CLIENT_HTTP) {
      httpPollCooldown -= dt;
      httpCursorAccum += dt;

      if (httpPhase == HTTP_IDLE) {
        if (!httpJoined) {
          if (httpPollCooldown <= 0.0f) {
            httpPollCooldown = 0.8f;
            beginHttpRequest(OP_JOIN, world, localX, localZ, localColor, localKing, localMounted, localYaw, localSwinging);
          }
        } else if (pendingActionCount > 0 || httpCursorAccum >= 0.35f) {
          httpCursorAccum = 0.0f;
          beginHttpRequest(OP_PUSH, world, localX, localZ, localColor, localKing, localMounted, localYaw, localSwinging);
        } else if (httpPollCooldown <= 0.0f) {
          httpPollCooldown = 0.25f;
          beginHttpRequest(OP_POLL, world, localX, localZ, localColor, localKing, localMounted, localYaw, localSwinging);
        }
      } else if (httpPhase == HTTP_CONNECTING) {
        httpOpTimer += dt;
        if (sendHttpPayload(httpOp, world, localX, localZ, localColor, localKing, localMounted, localYaw, localSwinging)) {
          httpPhase = HTTP_WAIT_RESP;
        } else if (httpOpTimer > 3.5f) {
          sockClose(httpSock);
          httpPhase = HTTP_IDLE;
          if (!httpJoined) {
            connectTimer += 3.5f;
            if (connectTimer > 7.5f) {
              closeSockets();
              role = ROLE_OFFLINE;
              std::snprintf(statusMsg, sizeof(statusMsg), "SERVIDOR WEB NO RESPONDE");
              if (outNotice) std::snprintf(outNotice, noticeLen, "SIN CONEXION A %u.%u.%u.%u:3000", targetIp[0], targetIp[1], targetIp[2], targetIp[3]);
            }
          }
        }
      } else if (httpPhase == HTTP_WAIT_RESP) {
        httpOpTimer += dt;
        int space = (int)sizeof(httpRx) - 1 - httpRxLen;
        if (space > 0 && httpSock >= 0) {
          int n = sockRecv(httpSock, httpRx + httpRxLen, space);
          if (n > 0) {
            httpRxLen += n;
          } else if (n == 0 || httpOpTimer > 2.0f) {
            if (httpRxLen > 0) {
              if (parseHttpResponse(world, localColor, outNotice, noticeLen)) changedTerrain = true;
            }
            sockClose(httpSock);
            httpPhase = HTTP_IDLE;
          }
        } else {
          if (httpRxLen > 0 && parseHttpResponse(world, localColor, outNotice, noticeLen)) changedTerrain = true;
          sockClose(httpSock);
          httpPhase = HTTP_IDLE;
        }
      }
    }

    // Periodic Cursor Broadcast (10 Hz) for TCP / Host
    if (connected && (role == ROLE_HOST_LAN || role == ROLE_CLIENT_TCP)) {
      cursorSendTimer += dt;
      if (cursorSendTimer >= 0.10f) {
        cursorSendTimer = 0.0f;
        sendCursor(localX, localZ, localColor, localKing, localMounted, localSwinging);
      }
    }

    // -------------------- MODE 4: AI KINGDOM BOT (ALLY OR RIVAL EMPIRE) --------------------
    if (aiBotEnabled) {
      bool isRival = aiRivalMode && (world.gameMode == MODE_COMBAT);
      uint8_t botColor = (uint8_t)(isRival ? ((localColor + 1) % 6) : ((localColor + 2) % 6));
      PeerMarker& bot = peers[MAX_PEERS - 1];
      bot.active = true;
      bot.platform = PLAT_VITA;
      bot.colorIdx = botColor;
      std::snprintf(bot.name, sizeof(bot.name), "%s", isRival ? "IA RIVAL" : "BOT ALIADO");

      float dx = aiGoalX - bot.x;
      float dz = aiGoalZ - bot.z;
      float d = std::hypot(dx, dz);
      if (d > 0.15f) {
        float sp = std::min(d, 4.5f * dt);
        bot.x += (dx / d) * sp;
        bot.z += (dz / d) * sp;
      }

      aiTimer -= dt;
      if (aiTimer <= 0.0f) {
        aiTimer = isRival ? 2.6f : 2.2f;
        aiRng = aiRng * 1664525U + 1013904223U;

        if (isRival) {
          // Verify if Rival AI still has its founded Town Center
          bool hasRivalCity = false;
          int milCount = 0;
          if (aiCityGx >= 0 && world.inBounds(aiCityGx, aiCityGz)) {
            int cid = KingdomWorld::idx(aiCityGx, aiCityGz);
            if (world.objKind[cid] == OBJ_TOWN_CENTER && world.objColor[cid] == botColor) {
              hasRivalCity = true;
            }
          }
          for (const auto& s : world.structures) {
            if (s.colorIdx == botColor && isMilitarySpawnerKind((ObjKind)s.kind)) ++milCount;
          }

          if (!hasRivalCity) {
            // Step 1: Pick clear dry land 17-25 tiles away from player and found Rival City!
            for (int tries = 0; tries < 16; ++tries) {
              aiRng = aiRng * 1664525U + 1013904223U;
              float ang = ((aiRng & 0xFFFFU) / 65535.0f) * 6.2831853f;
              float rad = 18.0f + (((aiRng >> 16) & 0xFFU) / 255.0f) * 7.0f;
              int cgx = std::clamp((int)std::round(localX + std::cos(ang) * rad), 8, WORLD_SIZE - 9);
              int cgz = std::clamp((int)std::round(localZ + std::sin(ang) * rad), 8, WORLD_SIZE - 9);
              int cid = KingdomWorld::idx(cgx, cgz);
              if (world.tileType[cid] != TILE_WATER && world.objKind[cid] == OBJ_NONE) {
                aiCityGx = cgx;
                aiCityGz = cgz;
                aiGoalX = (float)cgx;
                aiGoalZ = (float)cgz;
                world.applyToolAt(cgx, cgz, TOOL_TOWN_CENTER, 0, botColor, nullptr);
                sendTool(cgx, cgz, TOOL_TOWN_CENTER, 0, botColor);
                if (outNotice) std::snprintf(outNotice, noticeLen, "IA RIVAL FUNDO UNA CIUDAD!");
                break;
              }
            }
          } else {
            // Step 2: Build houses & military buildings (CUARTEL / GALERIA TIRO) around Rival City
            static const ToolId kRivalNeedMil[4] = {TOOL_BARRACKS, TOOL_ARCHERY, TOOL_BARRACKS, TOOL_TOWER};
            static const ToolId kRivalExpand[6] = {TOOL_HOUSE_A, TOOL_BARRACKS, TOOL_HOUSE_B, TOOL_ARCHERY, TOOL_TOWER, TOOL_WALL};
            ToolId chosen = (milCount < 2) ? kRivalNeedMil[aiStep % 4] : kRivalExpand[aiStep % 6];
            ++aiStep;

            for (int tries = 0; tries < 10; ++tries) {
              aiRng = aiRng * 1664525U + 1013904223U;
              int ox = ((int)(aiRng % 9)) - 4;
              int oz = ((int)((aiRng >> 8) % 9)) - 4;
              if (std::abs(ox) <= 1 && std::abs(oz) <= 1) continue;
              int gx = std::clamp(aiCityGx + ox, 4, WORLD_SIZE - 5);
              int gz = std::clamp(aiCityGz + oz, 4, WORLD_SIZE - 5);
              int id = KingdomWorld::idx(gx, gz);
              if (world.tileType[id] != TILE_WATER && (world.objKind[id] == OBJ_NONE || world.objKind[id] >= OBJ_WILD_PINE)) {
                uint8_t rot = (uint8_t)((aiRng >> 4) & 3);
                aiGoalX = (float)gx;
                aiGoalZ = (float)gz;
                world.applyToolAt(gx, gz, chosen, rot, botColor, nullptr);
                sendTool(gx, gz, chosen, rot, botColor);
                if (outNotice && (chosen == TOOL_BARRACKS || chosen == TOOL_ARCHERY)) {
                  std::snprintf(outNotice, noticeLen, "IA RIVAL CONSTRUYO %s!", kTools[chosen].name);
                }
                break;
              }
            }
          }
        } else {
          int gx = std::clamp((int)std::round(aiGoalX), 4, WORLD_SIZE - 5);
          int gz = std::clamp((int)std::round(aiGoalZ), 4, WORLD_SIZE - 5);
          static const ToolId kBotTools[6] = {
            TOOL_HOUSE_A, TOOL_HOUSE_B, TOOL_TOWER, TOOL_BANNER, TOOL_OAK, TOOL_MARKET
          };
          if (world.objKind[KingdomWorld::idx(gx, gz)] == OBJ_NONE &&
              world.tileType[KingdomWorld::idx(gx, gz)] != TILE_WATER) {
            ToolId bt = kBotTools[(aiRng >> 8) % 6];
            world.applyToolAt(gx, gz, bt, (uint8_t)((aiRng >> 4) & 3), botColor, nullptr);
          }
          int ox = ((int)((aiRng >> 16) % 13)) - 6;
          int oz = ((int)((aiRng >> 22) % 13)) - 6;
          aiGoalX = std::clamp(localX + (float)ox, 6.0f, (float)(WORLD_SIZE - 7));
          aiGoalZ = std::clamp(localZ + (float)oz, 6.0f, (float)(WORLD_SIZE - 7));
        }
      }
    }

    return changedTerrain;
  }
};
