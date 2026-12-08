import express from 'express';
import http from 'http';
import net from 'net';
import os from 'os';
import path from 'path';
import { fileURLToPath } from 'url';
import { WebSocketServer, WebSocket } from 'ws';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const PORT = Number(process.env.PORT || 3000);
const TCP_CROSSPLAY_PORT = Number(process.env.TCP_CROSSPLAY_PORT || 19450);

const GRID_SIZE = 384;
const MAX_ROOMS = 128;
const MAX_PLAYERS_PER_ROOM = 16;
const MAX_EVENTS_PER_ROOM = 4096;
const PLAYER_TTL_MS = 20000;

const TOOL_TO_ITEM: string[] = [
  'paint_grass',   // 0
  'paint_dirt',    // 1
  'paint_cobble',  // 2
  'paint_sand',    // 3
  'paint_snow',    // 4
  'paint_water',   // 5
  'elev_up',       // 6
  'elev_down',     // 7
  'town_center',   // 8
  'house_a',       // 9
  'house_b',       // 10
  'mill',          // 11
  'market',        // 12
  'blacksmith',    // 13
  'cathedral',     // 14
  'fountain',      // 15
  'wall',          // 16
  'gate',          // 17
  'tower',         // 18
  'castle',        // 19
  'bridge',        // 20
  'pine',          // 21
  'oak',           // 22
  'palm',          // 23
  'rocks',         // 24
  'orchard',       // 25
  'banner',        // 26
];

const ITEM_TO_TOOL = new Map<string, number>(TOOL_TO_ITEM.map((id, idx) => [id, idx]));

const TERRAIN_TYPE_TO_TOOL: Record<string, number> = {
  grass: 0,
  dirt: 1,
  cobble: 2,
  sand: 3,
  snow: 4,
  water: 5,
};

const PLAYER_COLORS = ['#b3342c', '#285da8', '#c8972c', '#2f7f4c', '#763b96', '#cfc4aa'];

const PLAT_LABELS: Record<number, string> = {
  0: 'WEB',
  1: 'VITA',
  2: '3DS',
  3: 'WIIU',
};

function platformToNum(p: unknown): number {
  if (typeof p === 'number' && p >= 0 && p <= 3) return Math.floor(p);
  const s = String(p || 'WEB').toUpperCase();
  if (s === 'VITA' || s === 'PSVITA') return 1;
  if (s === '3DS' || s === 'N3DS') return 2;
  if (s === 'WIIU' || s === 'WII U') return 3;
  return 0;
}

function colorToIdx(c: unknown): number {
  if (typeof c === 'number' && Number.isFinite(c)) {
    return ((Math.floor(c) % 6) + 6) % 6;
  }
  const s = String(c || '').toLowerCase();
  const idx = PLAYER_COLORS.indexOf(s);
  return idx >= 0 ? idx : 0;
}

function sanitizeRoomCode(raw: unknown): string {
  const clean = String(raw || '')
    .toUpperCase()
    .replace(/[^A-Z0-9_-]/g, '')
    .slice(0, 12);
  return clean.length >= 2 ? clean : 'VITA-MAIN';
}

function sanitizeName(raw: unknown, fallback = 'Monarca'): string {
  const clean = String(raw || '')
    .replace(/[<>&"'`|\r\n\t]/g, ' ')
    .trim()
    .slice(0, 16);
  return clean || fallback;
}

function sanitizeUid(raw: unknown): string {
  return String(raw || '')
    .replace(/[^A-Za-z0-9_-]/g, '')
    .slice(0, 40) || `obj_${Date.now().toString(36)}_${Math.random().toString(36).slice(2, 6)}`;
}

function clampGrid(n: unknown): number {
  const v = Math.round(Number(n));
  if (!Number.isFinite(v)) return 192;
  return Math.max(0, Math.min(GRID_SIZE - 1, v));
}

function clampCoord(n: unknown): number {
  const v = Number(n);
  if (!Number.isFinite(v)) return 192;
  return Math.max(0, Math.min(GRID_SIZE - 1, v));
}

interface RoomPlayer {
  id: string;
  slot: number;
  name: string;
  platform: number; // 0=WEB, 1=VITA, 2=3DS, 3=WIIU
  colorIdx: number;
  color: string;
  king: boolean;
  x: number;
  z: number;
  lastSeen: number;
}

interface StoredObject {
  uid: string;
  itemType: string;
  toolId: number;
  gx: number;
  gz: number;
  rotSteps: number;
  ownerId: string;
  bannerColor: string;
  colorIdx: number;
  cityName: string | null;
}

interface StoredTile {
  gx: number;
  gz: number;
  type: string;
  elev: number;
  toolId: number;
}

interface RoomEvent {
  seq: number;
  kind: 'T' | 'D' | 'R' | 'C' | 'W'; // Tool, Demolish, RemoveWild, Clear, RawTile
  gx: number;
  gz: number;
  toolId: number;
  rot: number;
  colorIdx: number;
  elev: number;
  uid: string;
  senderId: string;
  cityName: string | null;
}

interface TcpPeer {
  socket: net.Socket;
  playerId: string;
  roomCode: string;
  slot: number;
  rxBuf: Buffer;
}

interface WsPeer {
  ws: WebSocket;
  playerId: string;
  roomCode: string;
}

interface RoomState {
  code: string;
  seed: number;
  seq: number;
  nextSlot: number;
  players: Map<string, RoomPlayer>;
  objects: Map<string, StoredObject>; // cellKey -> obj
  uidToCell: Map<string, string>;
  tiles: Map<string, StoredTile>; // cellKey -> tile diff
  removedWild: Set<string>;
  events: RoomEvent[];
  wsClients: Set<WsPeer>;
  tcpClients: Set<TcpPeer>;
  updatedAt: number;
}

const rooms = new Map<string, RoomState>();

function getOrCreateRoom(codeRaw: unknown): RoomState {
  const code = sanitizeRoomCode(codeRaw);
  let room = rooms.get(code);
  if (room) {
    room.updatedAt = Date.now();
    return room;
  }
  if (rooms.size >= MAX_ROOMS) {
    let oldestCode: string | null = null;
    let oldestTime = Infinity;
    for (const [k, r] of rooms) {
      if (r.players.size === 0 && r.updatedAt < oldestTime) {
        oldestTime = r.updatedAt;
        oldestCode = k;
      }
    }
    if (oldestCode) rooms.delete(oldestCode);
  }
  room = {
    code,
    seed: 4219,
    seq: 1,
    nextSlot: 1,
    players: new Map(),
    objects: new Map(),
    uidToCell: new Map(),
    tiles: new Map(),
    removedWild: new Set(),
    events: [],
    wsClients: new Set(),
    tcpClients: new Set(),
    updatedAt: Date.now(),
  };
  rooms.set(code, room);
  return room;
}

function pruneStalePlayers(room: RoomState) {
  const now = Date.now();
  const activeWsIds = new Set<string>();
  const activeTcpIds = new Set<string>();
  for (const c of room.wsClients) if (c.playerId) activeWsIds.add(c.playerId);
  for (const c of room.tcpClients) if (c.playerId) activeTcpIds.add(c.playerId);

  for (const [id, p] of room.players) {
    if (activeWsIds.has(id) || activeTcpIds.has(id)) continue;
    if (now - p.lastSeen > PLAYER_TTL_MS) {
      room.players.delete(id);
      broadcastWs(room, { type: 'leave_room', senderId: id, playerId: id });
    }
  }
}

function upsertPlayer(
  room: RoomState,
  idRaw: unknown,
  nameRaw: unknown,
  platformRaw: unknown,
  colorRaw: unknown,
  x?: unknown,
  z?: unknown,
  king?: unknown
): RoomPlayer {
  const id = sanitizeUid(idRaw);
  let existing = room.players.get(id);
  const platform = platformToNum(platformRaw);
  const colorIdx = colorToIdx(colorRaw);
  if (!existing) {
    if (room.players.size >= MAX_PLAYERS_PER_ROOM) {
      pruneStalePlayers(room);
    }
    existing = {
      id,
      slot: (room.nextSlot++ % 250) + 1,
      name: sanitizeName(nameRaw, `${PLAT_LABELS[platform] || 'JUGADOR'}`),
      platform,
      colorIdx,
      color: PLAYER_COLORS[colorIdx],
      king: Boolean(king),
      x: x !== undefined ? clampCoord(x) : 192,
      z: z !== undefined ? clampCoord(z) : 192,
      lastSeen: Date.now(),
    };
    room.players.set(id, existing);
  } else {
    if (nameRaw !== undefined) existing.name = sanitizeName(nameRaw, existing.name);
    if (platformRaw !== undefined) existing.platform = platform;
    if (colorRaw !== undefined) {
      existing.colorIdx = colorIdx;
      existing.color = PLAYER_COLORS[colorIdx];
    }
    if (x !== undefined) existing.x = clampCoord(x);
    if (z !== undefined) existing.z = clampCoord(z);
    if (king !== undefined) existing.king = Boolean(king);
    existing.lastSeen = Date.now();
  }
  room.updatedAt = Date.now();
  return existing;
}

function pushRoomEvent(room: RoomState, ev: Omit<RoomEvent, 'seq'>): RoomEvent {
  const full: RoomEvent = { ...ev, seq: ++room.seq };
  room.events.push(full);
  if (room.events.length > MAX_EVENTS_PER_ROOM) {
    room.events.splice(0, room.events.length - MAX_EVENTS_PER_ROOM);
  }
  room.updatedAt = Date.now();
  return full;
}

// Binary Crossplay Packet (48 bytes fixed-size, little-endian, identical on PC/Vita/3DS/WiiU via explicit byte packing!)
// Magic: 0x43505832 ('CPX2')
const CPX_MAGIC = 0x43505832;
const CPX_PKT_SIZE = 48;
const PKT_JOIN = 1;
const PKT_WORLD_INIT = 2;
const PKT_TOOL = 3;
const PKT_DEMOLISH = 4;
const PKT_CURSOR = 5;
const PKT_SET_TILE_RAW = 6;
const PKT_CLEAR = 7;
const PKT_PEER_LEFT = 8;

function encodeCpxPacket(opts: {
  type: number;
  platform?: number;
  slot?: number;
  a?: number;
  b?: number;
  c?: number;
  gx?: number;
  gz?: number;
  hq?: number;
  extra?: number;
  seed?: number;
  name?: string;
  roomCode?: string;
}): Buffer {
  const buf = Buffer.alloc(CPX_PKT_SIZE);
  buf.writeUInt32LE(CPX_MAGIC >>> 0, 0);
  buf.writeUInt8((opts.type ?? 0) & 0xff, 4);
  buf.writeUInt8((opts.platform ?? 0) & 0xff, 5);
  buf.writeUInt8((opts.slot ?? 0) & 0xff, 6);
  buf.writeUInt8((opts.a ?? 0) & 0xff, 7);
  buf.writeUInt8((opts.b ?? 0) & 0xff, 8);
  buf.writeUInt8((opts.c ?? 0) & 0xff, 9);
  buf.writeInt16LE(opts.gx ?? 0, 10);
  buf.writeInt16LE(opts.gz ?? 0, 12);
  buf.writeInt16LE(opts.hq ?? 0, 14);
  buf.writeUInt16LE((opts.extra ?? 0) & 0xffff, 16);
  buf.writeUInt32LE((opts.seed ?? 0) >>> 0, 18);
  if (opts.name) {
    buf.write(opts.name.slice(0, 13), 22, 14, 'ascii');
  }
  if (opts.roomCode) {
    buf.write(opts.roomCode.slice(0, 11), 36, 12, 'ascii');
  }
  return buf;
}

function readAsciiZ(buf: Buffer, offset: number, len: number): string {
  const slice = buf.subarray(offset, offset + len);
  const z = slice.indexOf(0);
  return slice.subarray(0, z >= 0 ? z : len).toString('ascii');
}

function decodeCpxPacket(buf: Buffer) {
  return {
    magic: buf.readUInt32LE(0),
    type: buf.readUInt8(4),
    platform: buf.readUInt8(5),
    slot: buf.readUInt8(6),
    a: buf.readUInt8(7),
    b: buf.readUInt8(8),
    c: buf.readUInt8(9),
    gx: buf.readInt16LE(10),
    gz: buf.readInt16LE(12),
    hq: buf.readInt16LE(14),
    extra: buf.readUInt16LE(16),
    seed: buf.readUInt32LE(18),
    name: readAsciiZ(buf, 22, 14),
    roomCode: readAsciiZ(buf, 36, 12),
  };
}

function broadcastWs(room: RoomState, msg: Record<string, unknown>, excludeId?: string) {
  const payload = JSON.stringify({ ...msg, roomCode: room.code });
  for (const peer of room.wsClients) {
    if (excludeId && peer.playerId === excludeId) continue;
    if (peer.ws.readyState === WebSocket.OPEN) {
      try {
        peer.ws.send(payload);
      } catch {
        // ignore closed sockets
      }
    }
  }
}

function broadcastTcp(room: RoomState, pktBuf: Buffer, excludePlayerId?: string) {
  for (const peer of room.tcpClients) {
    if (excludePlayerId && peer.playerId === excludePlayerId) continue;
    try {
      if (!peer.socket.destroyed) peer.socket.write(pktBuf);
    } catch {
      // ignore
    }
  }
}

function applyToolMutation(
  room: RoomState,
  sender: RoomPlayer,
  gxRaw: unknown,
  gzRaw: unknown,
  toolIdRaw: unknown,
  rotRaw: unknown,
  colorRaw: unknown,
  uidRaw?: unknown,
  cityNameRaw?: unknown,
  skipTcpExclude?: boolean,
  skipWsExclude?: boolean
) {
  const gx = clampGrid(gxRaw);
  const gz = clampGrid(gzRaw);
  const toolId = Math.max(0, Math.min(TOOL_TO_ITEM.length - 1, Math.floor(Number(toolIdRaw) || 0)));
  const rot = ((Math.floor(Number(rotRaw) || 0) % 4) + 4) % 4;
  const colorIdx = colorRaw !== undefined ? colorToIdx(colorRaw) : sender.colorIdx;
  const itemType = TOOL_TO_ITEM[toolId];
  const cellKey = `${gx},${gz}`;

  if (toolId <= 5) {
    const tName = itemType.replace('paint_', '');
    const cur = room.tiles.get(cellKey);
    const elev = tName === 'water' ? -1 : Math.max(0, cur ? cur.elev : 1);
    room.tiles.set(cellKey, { gx, gz, type: tName, elev, toolId });
    room.removedWild.add(cellKey);
    pushRoomEvent(room, {
      kind: 'T',
      gx,
      gz,
      toolId,
      rot,
      colorIdx,
      elev,
      uid: '',
      senderId: sender.id,
      cityName: null,
    });
    broadcastWs(
      room,
      {
        type: 'paint_terrain',
        senderId: sender.id,
        changes: [{ gx, gz, type: tName, elev }],
      },
      skipWsExclude ? sender.id : undefined
    );
  } else if (toolId === 6 || toolId === 7) {
    const delta = toolId === 6 ? 1 : -1;
    const cur = room.tiles.get(cellKey);
    const prevElev = cur ? cur.elev : 1;
    const nextElev = Math.max(-1, Math.min(7, prevElev + delta));
    const nextType = nextElev < 0 ? 'water' : (cur?.type === 'water' ? 'grass' : (cur?.type || 'grass'));
    room.tiles.set(cellKey, { gx, gz, type: nextType, elev: nextElev, toolId });
    pushRoomEvent(room, {
      kind: 'T',
      gx,
      gz,
      toolId,
      rot,
      colorIdx,
      elev: nextElev,
      uid: '',
      senderId: sender.id,
      cityName: null,
    });
    broadcastWs(
      room,
      {
        type: 'paint_terrain',
        senderId: sender.id,
        changes: [{ gx, gz, type: nextType, elev: nextElev }],
      },
      skipWsExclude ? sender.id : undefined
    );
  } else {
    const uid = sanitizeUid(uidRaw);
    const prevCell = room.uidToCell.get(uid);
    if (prevCell) room.objects.delete(prevCell);
    const oldAtCell = room.objects.get(cellKey);
    if (oldAtCell) room.uidToCell.delete(oldAtCell.uid);

    const cityName = cityNameRaw ? sanitizeName(cityNameRaw, 'Ciudad') : null;
    const obj: StoredObject = {
      uid,
      itemType,
      toolId,
      gx,
      gz,
      rotSteps: rot,
      ownerId: sender.id,
      bannerColor: PLAYER_COLORS[colorIdx],
      colorIdx,
      cityName,
    };
    room.objects.set(cellKey, obj);
    room.uidToCell.set(uid, cellKey);
    room.removedWild.add(cellKey);

    pushRoomEvent(room, {
      kind: 'T',
      gx,
      gz,
      toolId,
      rot,
      colorIdx,
      elev: 0,
      uid,
      senderId: sender.id,
      cityName,
    });
    broadcastWs(
      room,
      {
        type: 'place_object',
        senderId: sender.id,
        objectUid: uid,
        itemType,
        gx,
        gz,
        rotSteps: rot,
        ownerId: sender.id,
        bannerColor: PLAYER_COLORS[colorIdx],
        cityName,
      },
      skipWsExclude ? sender.id : undefined
    );
  }

  broadcastTcp(
    room,
    encodeCpxPacket({
      type: PKT_TOOL,
      platform: sender.platform,
      slot: sender.slot,
      a: toolId,
      b: rot,
      c: colorIdx,
      gx,
      gz,
    }),
    skipTcpExclude ? sender.id : undefined
  );
}

function applyDemolishMutation(
  room: RoomState,
  sender: RoomPlayer,
  gxRaw: unknown,
  gzRaw: unknown,
  uidRaw?: unknown,
  skipTcpExclude?: boolean,
  skipWsExclude?: boolean
) {
  let gx = gxRaw !== undefined ? clampGrid(gxRaw) : -1;
  let gz = gzRaw !== undefined ? clampGrid(gzRaw) : -1;
  let uid = uidRaw ? String(uidRaw) : '';

  if (uid && room.uidToCell.has(uid)) {
    const ck = room.uidToCell.get(uid)!;
    const obj = room.objects.get(ck);
    if (obj) {
      gx = obj.gx;
      gz = obj.gz;
    }
    room.objects.delete(ck);
    room.uidToCell.delete(uid);
  } else if (gx >= 0 && gz >= 0) {
    const ck = `${gx},${gz}`;
    const obj = room.objects.get(ck);
    if (obj) {
      uid = obj.uid;
      room.uidToCell.delete(obj.uid);
      room.objects.delete(ck);
    }
  }

  if (gx < 0 || gz < 0) return;

  room.removedWild.add(`${gx},${gz}`);
  pushRoomEvent(room, {
    kind: 'D',
    gx,
    gz,
    toolId: 0,
    rot: 0,
    colorIdx: 0,
    elev: 0,
    uid,
    senderId: sender.id,
    cityName: null,
  });
  broadcastWs(
    room,
    {
      type: 'remove_object',
      senderId: sender.id,
      objectUid: uid,
      gx,
      gz,
    },
    skipWsExclude ? sender.id : undefined
  );
  broadcastTcp(
    room,
    encodeCpxPacket({
      type: PKT_DEMOLISH,
      platform: sender.platform,
      slot: sender.slot,
      gx,
      gz,
    }),
    skipTcpExclude ? sender.id : undefined
  );
}

function applyClearMutation(room: RoomState, sender: RoomPlayer, skipTcpExclude?: boolean, skipWsExclude?: boolean) {
  room.objects.clear();
  room.uidToCell.clear();
  pushRoomEvent(room, {
    kind: 'C',
    gx: 0,
    gz: 0,
    toolId: 0,
    rot: 0,
    colorIdx: 0,
    elev: 0,
    uid: '',
    senderId: sender.id,
    cityName: null,
  });
  broadcastWs(room, { type: 'clear_world', senderId: sender.id }, skipWsExclude ? sender.id : undefined);
  broadcastTcp(room, encodeCpxPacket({ type: PKT_CLEAR, platform: sender.platform, slot: sender.slot }), skipTcpExclude ? sender.id : undefined);
}

function broadcastCursor(room: RoomState, player: RoomPlayer, skipTcpExclude?: boolean, skipWsExclude?: boolean) {
  broadcastWs(
    room,
    {
      type: 'cursor_move',
      senderId: player.id,
      name: player.name,
      platform: PLAT_LABELS[player.platform] || 'WEB',
      color: player.color,
      colorIdx: player.colorIdx,
      king: player.king,
      gx: Math.round(player.x),
      gz: Math.round(player.z),
      x: player.x,
      z: player.z,
    },
    skipWsExclude ? player.id : undefined
  );
  broadcastTcp(
    room,
    encodeCpxPacket({
      type: PKT_CURSOR,
      platform: player.platform,
      slot: player.slot,
      a: player.colorIdx,
      b: player.king ? 1 : 0,
      gx: Math.round(player.x * 16),
      gz: Math.round(player.z * 16),
      name: player.name,
    }),
    skipTcpExclude ? player.id : undefined
  );
}

function buildWorldSnapshotForWs(room: RoomState) {
  return {
    version: 4,
    seed: room.seed,
    buildings: Array.from(room.objects.values()).map((o) => ({
      uid: o.uid,
      type: o.itemType,
      gx: o.gx,
      gz: o.gz,
      rotSteps: o.rotSteps,
      ownerId: o.ownerId,
      bannerColor: o.bannerColor,
      cityName: o.cityName,
    })),
    terrainDiffs: Array.from(room.tiles.values()).map((t) => ({
      gx: t.gx,
      gz: t.gz,
      type: t.type,
      elev: t.elev,
    })),
    removedWild: Array.from(room.removedWild),
  };
}

function serializePlayersList(room: RoomState) {
  return Array.from(room.players.values()).map((p) => ({
    id: p.id,
    slot: p.slot,
    name: p.name,
    platform: PLAT_LABELS[p.platform] || 'WEB',
    platformNum: p.platform,
    colorIdx: p.colorIdx,
    color: p.color,
    king: p.king,
    x: p.x,
    z: p.z,
  }));
}

function getLocalLanIps(): string[] {
  const ips: string[] = [];
  const ifaces = os.networkInterfaces();
  for (const list of Object.values(ifaces)) {
    if (!list) continue;
    for (const addr of list) {
      if (addr.family === 'IPv4' && !addr.internal) {
        ips.push(addr.address);
      }
    }
  }
  return ips;
}

async function startServer() {
  const app = express();
  app.use(express.json({ limit: '1mb' }));
  app.use(express.text({ type: ['text/plain', 'application/x-reino'], limit: '128kb' }));

  app.get('/api/health', (_req, res) => {
    res.json({ ok: true, rooms: rooms.size, port: PORT, tcpPort: TCP_CROSSPLAY_PORT });
  });

  app.get('/api/crossplay/info', (_req, res) => {
    const activeRooms = Array.from(rooms.values())
      .filter((r) => r.players.size > 0 || r.objects.size > 0)
      .slice(0, 12)
      .map((r) => ({
        code: r.code,
        players: r.players.size,
        objects: r.objects.size,
        platforms: Array.from(new Set(Array.from(r.players.values()).map((p) => PLAT_LABELS[p.platform] || 'WEB'))),
      }));
    res.json({
      ok: true,
      httpPort: PORT,
      tcpPort: TCP_CROSSPLAY_PORT,
      lanIps: getLocalLanIps(),
      activeRooms,
    });
  });

  // Console/Web unified join endpoint
  app.post('/api/crossplay/join', (req, res) => {
    const fmt = String(req.query.fmt || 'json');
    let body: Record<string, unknown> = {};
    if (typeof req.body === 'string') {
      const parts = req.body.trim().split('|');
      body = {
        roomCode: parts[0],
        playerId: parts[1],
        platform: parts[2],
        colorIdx: parts[3],
        name: parts[4],
        seed: parts[5],
      };
    } else if (req.body && typeof req.body === 'object') {
      body = req.body as Record<string, unknown>;
    }

    const room = getOrCreateRoom(body.roomCode);
    pruneStalePlayers(room);
    if (typeof body.seed === 'number' && Number.isFinite(body.seed) && room.objects.size === 0 && room.players.size === 0) {
      room.seed = (body.seed >>> 0) || 4219;
    }

    const player = upsertPlayer(
      room,
      body.playerId || `c_${Date.now().toString(36)}`,
      body.name,
      body.platform,
      body.colorIdx,
      body.x,
      body.z,
      body.king
    );

    broadcastWs(
      room,
      {
        type: 'join_room',
        senderId: player.id,
        player: {
          id: player.id,
          name: player.name,
          platform: PLAT_LABELS[player.platform] || 'WEB',
          color: player.color,
          colorIdx: player.colorIdx,
        },
      },
      player.id
    );
    broadcastTcp(
      room,
      encodeCpxPacket({
        type: PKT_JOIN,
        platform: player.platform,
        slot: player.slot,
        a: player.colorIdx,
        gx: Math.round(player.x),
        gz: Math.round(player.z),
        name: player.name,
        roomCode: room.code,
      }),
      player.id
    );

    if (fmt === 'txt') {
      const lines: string[] = [];
      lines.push(`OK|${room.code}|${room.seq}|${room.seed}|${player.slot}|${player.id}`);
      for (const p of room.players.values()) {
        if (p.id === player.id) continue;
        lines.push(`P|${p.slot}|${p.platform}|${p.colorIdx}|${p.king ? 1 : 0}|${p.x.toFixed(2)}|${p.z.toFixed(2)}|${p.name}`);
      }
      for (const t of room.tiles.values()) {
        lines.push(`W|${t.gx}|${t.gz}|${t.toolId}|${t.elev}`);
      }
      for (const o of room.objects.values()) {
        lines.push(`O|${o.gx}|${o.gz}|${o.toolId}|${o.rotSteps}|${o.colorIdx}`);
      }
      res.type('text/plain').send(lines.join('\n') + '\n');
      return;
    }

    res.json({
      ok: true,
      roomCode: room.code,
      seq: room.seq,
      seed: room.seed,
      player,
      players: serializePlayersList(room),
      snapshot: buildWorldSnapshotForWs(room),
    });
  });

  // Console/Web HTTP push mutations
  app.post('/api/crossplay/push', (req, res) => {
    const fmt = String(req.query.fmt || 'json');

    if (typeof req.body === 'string') {
      const lines = req.body.split(/\r?\n/).map((l) => l.trim()).filter(Boolean);
      let roomCode = String(req.query.room || 'VITA-MAIN');
      let playerId = String(req.query.playerId || '');
      let platform = String(req.query.platform || 'VITA');
      let room = getOrCreateRoom(roomCode);
      let sender = playerId ? room.players.get(sanitizeUid(playerId)) : undefined;

      for (const line of lines) {
        const parts = line.split('|');
        const cmd = parts[0];
        if (cmd === 'HEAD') {
          roomCode = parts[1] || roomCode;
          playerId = parts[2] || playerId;
          platform = parts[3] || platform;
          room = getOrCreateRoom(roomCode);
          sender = upsertPlayer(room, playerId, parts[5], platform, parts[4]);
        } else {
          if (!sender) sender = upsertPlayer(room, playerId || 'anon', undefined, platform, 0);
          if (cmd === 'CUR') {
            sender.x = clampCoord(parts[1]);
            sender.z = clampCoord(parts[2]);
            sender.king = parts[3] === '1';
            if (parts[4] !== undefined) {
              sender.colorIdx = colorToIdx(parts[4]);
              sender.color = PLAYER_COLORS[sender.colorIdx];
            }
            sender.lastSeen = Date.now();
            broadcastCursor(room, sender, false, false);
          } else if (cmd === 'TOOL') {
            applyToolMutation(room, sender, parts[1], parts[2], parts[3], parts[4], parts[5]);
          } else if (cmd === 'DEMO') {
            applyDemolishMutation(room, sender, parts[1], parts[2]);
          } else if (cmd === 'CLEAR') {
            applyClearMutation(room, sender);
          }
        }
      }
      if (fmt === 'txt') {
        res.type('text/plain').send(`OK|${room.seq}\n`);
      } else {
        res.json({ ok: true, seq: room.seq });
      }
      return;
    }

    const body = (req.body || {}) as Record<string, unknown>;
    const room = getOrCreateRoom(body.roomCode);
    const sender = upsertPlayer(
      room,
      body.playerId || `c_${Date.now().toString(36)}`,
      body.name,
      body.platform,
      body.colorIdx,
      body.x,
      body.z,
      body.king
    );

    if (body.x !== undefined && body.z !== undefined) {
      broadcastCursor(room, sender, false, false);
    }

    const actions = Array.isArray(body.actions) ? body.actions : [];
    for (const act of actions) {
      if (!act || typeof act !== 'object') continue;
      const a = act as Record<string, unknown>;
      if (a.type === 'tool' || a.type === 'place_object') {
        const tid = a.toolId !== undefined ? a.toolId : ITEM_TO_TOOL.get(String(a.itemType || ''));
        if (tid !== undefined) {
          applyToolMutation(room, sender, a.gx, a.gz, tid, a.rotSteps ?? a.rot, a.colorIdx ?? a.bannerColor, a.uid ?? a.objectUid, a.cityName);
        }
      } else if (a.type === 'demolish' || a.type === 'remove_object') {
        applyDemolishMutation(room, sender, a.gx, a.gz, a.uid ?? a.objectUid);
      } else if (a.type === 'clear') {
        applyClearMutation(room, sender);
      }
    }

    if (fmt === 'txt') {
      res.type('text/plain').send(`OK|${room.seq}\n`);
    } else {
      res.json({ ok: true, seq: room.seq });
    }
  });

  // Console/Web HTTP poll endpoint
  app.get('/api/crossplay/poll', (req, res) => {
    const room = getOrCreateRoom(req.query.room);
    const playerId = req.query.playerId ? sanitizeUid(req.query.playerId) : '';
    const since = Math.max(0, Math.floor(Number(req.query.since) || 0));
    const fmt = String(req.query.fmt || 'json');

    if (playerId) {
      const p = room.players.get(playerId);
      if (p) p.lastSeen = Date.now();
    }
    pruneStalePlayers(room);

    const events = room.events.filter((e) => e.seq > since && e.senderId !== playerId);

    if (fmt === 'txt') {
      const lines: string[] = [`S|${room.seq}`];
      for (const p of room.players.values()) {
        if (p.id === playerId) continue;
        lines.push(`P|${p.slot}|${p.platform}|${p.colorIdx}|${p.king ? 1 : 0}|${p.x.toFixed(2)}|${p.z.toFixed(2)}|${p.name}`);
      }
      for (const e of events) {
        lines.push(`E|${e.seq}|${e.kind}|${e.gx}|${e.gz}|${e.toolId}|${e.rot}|${e.colorIdx}|${e.elev}`);
      }
      res.type('text/plain').send(lines.join('\n') + '\n');
      return;
    }

    res.json({
      ok: true,
      roomCode: room.code,
      seq: room.seq,
      players: serializePlayersList(room),
      events,
    });
  });

  const server = http.createServer(app);

  // =========================================================================
  // WebSocket Server (/ws) for Web Browsers & Mobile Web Clients
  // =========================================================================
  const wss = new WebSocketServer({ server, path: '/ws' });
  wss.on('connection', (ws) => {
    const peer: WsPeer = { ws, playerId: '', roomCode: '' };

    ws.on('message', (rawData) => {
      let msg: Record<string, unknown>;
      try {
        msg = JSON.parse(rawData.toString());
      } catch {
        return;
      }
      if (!msg || typeof msg.type !== 'string') return;

      const roomCode = sanitizeRoomCode(msg.roomCode || peer.roomCode);
      const room = getOrCreateRoom(roomCode);

      if (msg.type === 'join_room' && msg.player && typeof msg.player === 'object') {
        const pInfo = msg.player as Record<string, unknown>;
        const playerId = sanitizeUid(pInfo.id || msg.senderId);

        // Detach from any previous room
        if (peer.roomCode && peer.roomCode !== room.code) {
          const oldRoom = rooms.get(peer.roomCode);
          if (oldRoom) {
            oldRoom.wsClients.delete(peer);
            oldRoom.players.delete(peer.playerId);
            broadcastWs(oldRoom, { type: 'leave_room', senderId: peer.playerId, playerId: peer.playerId });
          }
        }

        peer.playerId = playerId;
        peer.roomCode = room.code;
        room.wsClients.add(peer);

        const player = upsertPlayer(
          room,
          playerId,
          pInfo.name,
          pInfo.platform || 'WEB',
          pInfo.color ?? pInfo.colorIdx,
          pInfo.x,
          pInfo.z,
          pInfo.king
        );

        // Acknowledge existing players & world state immediately to the joiner
        try {
          ws.send(JSON.stringify({
            type: 'room_roster',
            roomCode: room.code,
            seed: room.seed,
            players: serializePlayersList(room),
          }));
          if (room.objects.size > 0 || room.tiles.size > 0 || room.removedWild.size > 0) {
            ws.send(JSON.stringify({
              type: 'sync_state',
              roomCode: room.code,
              senderId: 'server',
              targetId: player.id,
              snapshot: buildWorldSnapshotForWs(room),
            }));
          }
        } catch {
          // ignore
        }

        broadcastWs(
          room,
          {
            type: 'join_room',
            senderId: player.id,
            player: {
              id: player.id,
              name: player.name,
              platform: PLAT_LABELS[player.platform] || 'WEB',
              color: player.color,
              colorIdx: player.colorIdx,
            },
          },
          player.id
        );
        broadcastTcp(
          room,
          encodeCpxPacket({
            type: PKT_JOIN,
            platform: player.platform,
            slot: player.slot,
            a: player.colorIdx,
            gx: Math.round(player.x),
            gz: Math.round(player.z),
            name: player.name,
            roomCode: room.code,
          }),
          player.id
        );
        return;
      }

      if (!peer.playerId) return;
      const sender = upsertPlayer(room, peer.playerId, undefined, 'WEB', undefined);

      if (msg.type === 'place_object') {
        const tid = ITEM_TO_TOOL.get(String(msg.itemType || ''));
        if (tid !== undefined) {
          applyToolMutation(
            room,
            sender,
            msg.gx,
            msg.gz,
            tid,
            msg.rotSteps,
            msg.bannerColor,
            msg.objectUid,
            msg.cityName,
            false,
            true
          );
        }
      } else if (msg.type === 'remove_object') {
        applyDemolishMutation(room, sender, msg.gx, msg.gz, msg.objectUid, false, true);
      } else if (msg.type === 'paint_terrain' && Array.isArray(msg.changes)) {
        for (const ch of msg.changes) {
          if (!ch || typeof ch !== 'object') continue;
          const c = ch as Record<string, unknown>;
          const gx = clampGrid(c.gx);
          const gz = clampGrid(c.gz);
          const tStr = String(c.type || 'grass');
          const elev = Math.max(-1, Math.min(7, Math.round(Number(c.elev) || 0)));
          const toolId = TERRAIN_TYPE_TO_TOOL[tStr] ?? 0;
          const cellKey = `${gx},${gz}`;
          const prev = room.tiles.get(cellKey);
          room.tiles.set(cellKey, { gx, gz, type: tStr, elev, toolId });
          room.removedWild.add(cellKey);

          const isElevChange = prev ? prev.elev !== elev : elev !== 1;
          const emitTool = isElevChange && tStr !== 'water' ? (elev > (prev?.elev ?? 1) ? 6 : 7) : toolId;

          pushRoomEvent(room, {
            kind: 'W',
            gx,
            gz,
            toolId: TERRAIN_TYPE_TO_TOOL[tStr] ?? 0,
            rot: 0,
            colorIdx: 0,
            elev,
            uid: '',
            senderId: sender.id,
            cityName: null,
          });
          broadcastTcp(
            room,
            encodeCpxPacket({
              type: PKT_SET_TILE_RAW,
              platform: sender.platform,
              slot: sender.slot,
              a: 0,
              b: 0,
              c: 0,
              gx,
              gz,
              hq: Math.round(elev * 28),
              extra: emitTool <= 5 ? emitTool : (TERRAIN_TYPE_TO_TOOL[tStr] ?? 0),
            }),
            sender.id
          );
        }
        broadcastWs(room, msg, sender.id);
      } else if (msg.type === 'remove_wild') {
        const gx = clampGrid(msg.gx);
        const gz = clampGrid(msg.gz);
        room.removedWild.add(`${gx},${gz}`);
        pushRoomEvent(room, {
          kind: 'R',
          gx,
          gz,
          toolId: 0,
          rot: 0,
          colorIdx: 0,
          elev: 0,
          uid: '',
          senderId: sender.id,
          cityName: null,
        });
        broadcastWs(room, msg, sender.id);
        broadcastTcp(
          room,
          encodeCpxPacket({ type: PKT_DEMOLISH, platform: sender.platform, slot: sender.slot, gx, gz }),
          sender.id
        );
      } else if (msg.type === 'clear_world') {
        applyClearMutation(room, sender, false, true);
      } else if (msg.type === 'cursor_move') {
        sender.x = clampCoord(msg.x ?? msg.gx);
        sender.z = clampCoord(msg.z ?? msg.gz);
        sender.king = Boolean(msg.king);
        if (msg.name) sender.name = sanitizeName(msg.name, sender.name);
        if (msg.color !== undefined) {
          sender.colorIdx = colorToIdx(msg.color);
          sender.color = PLAYER_COLORS[sender.colorIdx];
        }
        sender.lastSeen = Date.now();
        broadcastCursor(room, sender, false, true);
      } else if (msg.type === 'sync_state' && msg.snapshot && typeof msg.snapshot === 'object') {
        const snap = msg.snapshot as Record<string, unknown>;
        if (room.objects.size === 0 && Array.isArray(snap.buildings)) {
          for (const b of snap.buildings) {
            if (!b || typeof b !== 'object') continue;
            const rec = b as Record<string, unknown>;
            const tid = ITEM_TO_TOOL.get(String(rec.type || ''));
            if (tid === undefined) continue;
            const gx = clampGrid(rec.gx);
            const gz = clampGrid(rec.gz);
            const uid = sanitizeUid(rec.uid);
            const cIdx = colorToIdx(rec.bannerColor);
            const ck = `${gx},${gz}`;
            room.objects.set(ck, {
              uid,
              itemType: String(rec.type),
              toolId: tid,
              gx,
              gz,
              rotSteps: ((Math.floor(Number(rec.rotSteps) || 0) % 4) + 4) % 4,
              ownerId: sanitizeUid(rec.ownerId || sender.id),
              bannerColor: PLAYER_COLORS[cIdx],
              colorIdx: cIdx,
              cityName: rec.cityName ? sanitizeName(rec.cityName) : null,
            });
            room.uidToCell.set(uid, ck);
          }
          if (Array.isArray(snap.terrainDiffs)) {
            for (const t of snap.terrainDiffs) {
              if (!t || typeof t !== 'object') continue;
              const td = t as Record<string, unknown>;
              const gx = clampGrid(td.gx);
              const gz = clampGrid(td.gz);
              const typeStr = String(td.type || 'grass');
              const elev = Math.max(-1, Math.min(7, Math.round(Number(td.elev) || 0)));
              room.tiles.set(`${gx},${gz}`, {
                gx,
                gz,
                type: typeStr,
                elev,
                toolId: TERRAIN_TYPE_TO_TOOL[typeStr] ?? 0,
              });
            }
          }
          if (Array.isArray(snap.removedWild)) {
            for (const rw of snap.removedWild) {
              const [gxS, gzS] = String(rw).split(',');
              room.removedWild.add(`${clampGrid(gxS)},${clampGrid(gzS)}`);
            }
          }
        }
        broadcastWs(room, msg, sender.id);
      } else if (msg.type === 'leave_room') {
        room.wsClients.delete(peer);
        room.players.delete(peer.playerId);
        broadcastWs(room, { type: 'leave_room', senderId: peer.playerId, playerId: peer.playerId }, peer.playerId);
        broadcastTcp(
          room,
          encodeCpxPacket({ type: PKT_PEER_LEFT, platform: sender.platform, slot: sender.slot }),
          peer.playerId
        );
        peer.roomCode = '';
      } else {
        broadcastWs(room, msg, sender.id);
      }
    });

    ws.on('close', () => {
      if (!peer.roomCode) return;
      const room = rooms.get(peer.roomCode);
      if (!room) return;
      const existing = room.players.get(peer.playerId);
      room.wsClients.delete(peer);
      room.players.delete(peer.playerId);
      broadcastWs(room, { type: 'leave_room', senderId: peer.playerId, playerId: peer.playerId });
      if (existing) {
        broadcastTcp(
          room,
          encodeCpxPacket({ type: PKT_PEER_LEFT, platform: existing.platform, slot: existing.slot })
        );
      }
    });
  });

  // =========================================================================
  // Direct Native Console TCP Relay (Port 19450) for PS Vita / 3DS / Wii U
  // Joins the exact same rooms shared with WebSockets & HTTP API!
  // =========================================================================
  const tcpServer = net.createServer((socket) => {
    socket.setNoDelay(true);
    const peer: TcpPeer = {
      socket,
      playerId: `tcp_${Date.now().toString(36)}_${Math.random().toString(36).slice(2, 6)}`,
      roomCode: '',
      slot: 0,
      rxBuf: Buffer.alloc(0),
    };

    socket.on('data', (chunk) => {
      peer.rxBuf = Buffer.concat([peer.rxBuf, chunk]);
      while (peer.rxBuf.length >= CPX_PKT_SIZE) {
        const magic = peer.rxBuf.readUInt32LE(0);
        if (magic !== CPX_MAGIC) {
          peer.rxBuf = peer.rxBuf.subarray(1);
          continue;
        }
        const pktBuf = peer.rxBuf.subarray(0, CPX_PKT_SIZE);
        peer.rxBuf = peer.rxBuf.subarray(CPX_PKT_SIZE);
        const pkt = decodeCpxPacket(pktBuf);

        if (pkt.type === PKT_JOIN) {
          const room = getOrCreateRoom(pkt.roomCode || peer.roomCode || 'VITA-MAIN');
          if (peer.roomCode && peer.roomCode !== room.code) {
            const oldR = rooms.get(peer.roomCode);
            oldR?.tcpClients.delete(peer);
          }
          peer.roomCode = room.code;
          room.tcpClients.add(peer);

          const p = upsertPlayer(
            room,
            peer.playerId,
            pkt.name || `${PLAT_LABELS[pkt.platform] || 'CONSOLA'}`,
            pkt.platform,
            pkt.a,
            pkt.gx,
            pkt.gz,
            pkt.b !== 0
          );
          peer.slot = p.slot;

          // Send assigned world seed + existing players + existing buildings
          socket.write(encodeCpxPacket({
            type: PKT_WORLD_INIT,
            platform: 0,
            slot: p.slot,
            seed: room.seed,
            roomCode: room.code,
          }));
          for (const other of room.players.values()) {
            if (other.id === p.id) continue;
            socket.write(encodeCpxPacket({
              type: PKT_JOIN,
              platform: other.platform,
              slot: other.slot,
              a: other.colorIdx,
              b: other.king ? 1 : 0,
              gx: Math.round(other.x),
              gz: Math.round(other.z),
              name: other.name,
              roomCode: room.code,
            }));
          }
          for (const t of room.tiles.values()) {
            socket.write(encodeCpxPacket({
              type: PKT_SET_TILE_RAW,
              platform: 0,
              slot: 0,
              a: 0,
              b: 0,
              c: 0,
              gx: t.gx,
              gz: t.gz,
              hq: Math.round(t.elev * 28),
              extra: t.toolId <= 5 ? t.toolId : 0,
            }));
          }
          for (const o of room.objects.values()) {
            socket.write(encodeCpxPacket({
              type: PKT_TOOL,
              platform: 0,
              slot: 0,
              a: o.toolId,
              b: o.rotSteps,
              c: o.colorIdx,
              gx: o.gx,
              gz: o.gz,
            }));
          }

          broadcastWs(
            room,
            {
              type: 'join_room',
              senderId: p.id,
              player: {
                id: p.id,
                name: p.name,
                platform: PLAT_LABELS[p.platform] || 'CONSOLA',
                color: p.color,
                colorIdx: p.colorIdx,
              },
            },
            p.id
          );
          broadcastTcp(
            room,
            encodeCpxPacket({
              type: PKT_JOIN,
              platform: p.platform,
              slot: p.slot,
              a: p.colorIdx,
              gx: Math.round(p.x),
              gz: Math.round(p.z),
              name: p.name,
              roomCode: room.code,
            }),
            p.id
          );
          continue;
        }

        if (!peer.roomCode) continue;
        const room = getOrCreateRoom(peer.roomCode);
        const sender = upsertPlayer(room, peer.playerId, pkt.name || undefined, pkt.platform, pkt.a);

        if (pkt.type === PKT_TOOL) {
          applyToolMutation(room, sender, pkt.gx, pkt.gz, pkt.a, pkt.b, pkt.c, undefined, undefined, true, false);
        } else if (pkt.type === PKT_DEMOLISH) {
          applyDemolishMutation(room, sender, pkt.gx, pkt.gz, undefined, true, false);
        } else if (pkt.type === PKT_CURSOR) {
          sender.x = clampCoord(pkt.gx / 16.0);
          sender.z = clampCoord(pkt.gz / 16.0);
          sender.king = pkt.b !== 0;
          sender.colorIdx = colorToIdx(pkt.a);
          sender.color = PLAYER_COLORS[sender.colorIdx];
          sender.lastSeen = Date.now();
          broadcastCursor(room, sender, true, false);
        } else if (pkt.type === PKT_CLEAR) {
          applyClearMutation(room, sender, true, false);
        }
      }
    });

    const cleanup = () => {
      if (!peer.roomCode) return;
      const room = rooms.get(peer.roomCode);
      if (!room) return;
      const existing = room.players.get(peer.playerId);
      room.tcpClients.delete(peer);
      room.players.delete(peer.playerId);
      broadcastWs(room, { type: 'leave_room', senderId: peer.playerId, playerId: peer.playerId });
      if (existing) {
        broadcastTcp(
          room,
          encodeCpxPacket({ type: PKT_PEER_LEFT, platform: existing.platform, slot: existing.slot })
        );
      }
    };
    socket.on('close', cleanup);
    socket.on('error', cleanup);
  });

  tcpServer.on('error', () => {
    // Optional direct LAN TCP port may be blocked in restricted containers; HTTP+WS on port 3000 remain active.
  });
  try {
    tcpServer.listen(TCP_CROSSPLAY_PORT, '0.0.0.0');
  } catch {
    // ignore
  }

  // =========================================================================
  // Vite Middleware (Dev) or Static Dist Serving (Prod)
  // =========================================================================
  if (process.env.NODE_ENV !== 'production') {
    const { createServer: createViteServer } = await import('vite');
    const vite = await createViteServer({
      server: { middlewareMode: true, hmr: process.env.DISABLE_HMR !== 'true' },
      appType: 'spa',
    });
    app.use(vite.middlewares);
  } else {
    const distDir = path.resolve(__dirname, 'dist');
    app.use(express.static(distDir));
    app.get('*', (_req, res) => {
      res.sendFile(path.join(distDir, 'index.html'));
    });
  }

  server.listen(PORT, '0.0.0.0', () => {
    console.log(`Reino de Bolsillo Crossplay Server listening on http://0.0.0.0:${PORT}`);
  });
}

startServer();
