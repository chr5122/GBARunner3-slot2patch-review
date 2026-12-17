#!/usr/bin/env node
/**
 * Copyright (c) 2026 chr5122
 * GBARunner3 v1.4 Virtual Link Cable (UDP) <-> Celio (Socket.IO) 2-Player Bridge MVP
 *
 * Bridges a native DS Wi-Fi GBARunner3 v1.4 console (L+R+Y Virtual Link Cable)
 * to a Celio online room (browser mGBA on celi0.link, GB-Link GBA, Switch LDN, etc.)
 * with ZERO changes to the DS .nds binary.
 */

import dgram from "node:dgram";
import crypto from "node:crypto";
import { io } from "socket.io-client";

// --- GBARunner3 UDP Relay & Wire constants ---
const G3_MAGIC = Buffer.from("G3");
const G3_VER = 1;
const G3_HDR_LEN = 12;
const MSG_ECHO_REQ = 1;
const MSG_ECHO_ACK = 2;
const MSG_DATA = 3;
const MSG_PING = 4;
const MSG_PONG = 5;

const WIRE_MAGIC = 0x31524647; // "GFR1" LE
const WIRE_HDR_LEN = 24;       // magic(4) + seq(4) + type(4) + sender(4) + recipient(4) + length(4)
const MT_ADV = 1;
const MT_JOIN = 2;
const MT_JOINED = 3;
const MT_PAYLOAD = 4;
const MT_LEAVE = 5;

const RS_ADV_MAGIC = 0x52534c4b; // "RSLK"
const RS_GO_MAGIC = 0x5253474f;  // "RSGO"

// --- Celio constants ---
const DEFAULT_CELIO_URL = "wss://celio-server.up.railway.app:443";
const LINK_STATUS = {
  AwaitMode: 0xff02,
  HandshakeReceived: 0xff03,
  HandshakeFinished: 0xff04,
  LinkConnected: 0xff05,
  LinkReconnecting: 0xff06,
  LinkClosed: 0xff07,
};
const CMD_TYPE = {
  PlayerSettings: 0x10,
  SetModeSlave: 0x11,
  StartHandshake: 0x12,
  ConnectLink: 0x13,
};
const DATA_ARRAY_LEN = 51;
const SEAT_BLOCK_SIZE = 17;
const BLOCKS_PER_PACKET = 3;
const LINKCMD_CONT_BLOCK = 0x8888;
const LINKCMD_SEND_HELD_KEYS = 0xcafe;
const LINKCMD_READY_CLOSE_LINK = 0x5fff;
const LINK_KEY_CODE_EMPTY = 0x0011;
const LINK_KEY_CODE_EXIT_ROOM = 0x0017;

// --- CLI parsing ---
function parseArgs(argv) {
  const args = {
    relayHost: null,
    relayPort: 37373,
    localPort: null,
    udpRoom: 1234,
    celioRoom: null,
    celioUrl: DEFAULT_CELIO_URL,
    verbose: false,
  };
  for (let i = 2; i < argv.length; i++) {
    const k = argv[i];
    if (k === "--relay" && argv[i + 1]) {
      const val = argv[++i];
      const idx = val.lastIndexOf(":");
      if (idx > 0) {
        args.relayHost = val.slice(0, idx);
        args.relayPort = parseInt(val.slice(idx + 1), 10) || 37373;
      } else {
        args.relayHost = val;
      }
    } else if (k === "--local") {
      args.localPort = 37373;
    } else if (k === "--local-port" && argv[i + 1]) {
      args.localPort = parseInt(argv[++i], 10) || 37373;
    } else if (k === "--room" && argv[i + 1]) {
      args.udpRoom = parseInt(argv[++i], 10);
    } else if (k === "--celio-room" && argv[i + 1]) {
      args.celioRoom = argv[++i];
    } else if (k === "--celio-url" && argv[i + 1]) {
      args.celioUrl = argv[++i];
    } else if (k === "-v" || k === "--verbose") {
      args.verbose = true;
    } else if (k === "-h" || k === "--help") {
      console.log(`Usage:
  node celio_udp_bridge.mjs --relay <HOST[:PORT]> --room <UDP_ROOM> [--celio-room <4-DIGIT>] [-v]
  node celio_udp_bridge.mjs --local [--local-port 37373] --room <UDP_ROOM> [--celio-room <4-DIGIT>] [-v]

Options:
  --relay <host[:port]>  Connect to an existing gbr3_relay.py UDP server (default port 37373)
  --local                Run built-in local UDP listener on 0.0.0.0:37373 (no relay needed)
  --room <id>            GBR3 UDP room ID (default: 1234)
  --celio-room <4digit>  Join an existing Celio room; omit to create a new 2-player room
  --celio-url <wss://..> Celio server URL (default: ${DEFAULT_CELIO_URL})
  -v, --verbose          Print frame-level debug logs`);
      process.exit(0);
    }
  }
  if (!args.relayHost && !args.localPort) {
    console.error("Error: specify either --relay <host[:port]> or --local");
    process.exit(1);
  }
  return args;
}

const cfg = parseArgs(process.argv);
const log = (...m) => console.log(`[${new Date().toISOString().slice(11, 23)}]`, ...m);
const vlog = (...m) => { if (cfg.verbose) log("[DBG]", ...m); };

// --- Bridge state ---
const myCid = (crypto.randomBytes(2).readUInt16LE(0) || 0x4345) & 0xffff;
let udpSeq = 1;
let wireSeq = 1;

// Local mode peer tracking
let dsUdpAddr = null; // { address, port }

// Celio state
let celioSocket = null;
let celioSessionId = null;
let mySeat = null;        // 0 = DS is Master, 1 = DS is Slave
let playerCount = 2;
let celioPhase = "init";  // init -> inRoom -> awaitSettings -> awaitStartHandshake -> awaitConnect -> linked -> reconnecting
let celioTxSeq = 0;
let celioRxExpected = 0;
let celioLinkAcked = false;
let statusGeneration = 0;
let lastJoinAt = 0;
let lastAdvAt = 0;
let lastDsSeq = 0;
let lastDsAt = 0;
let peerFrameSeen = false;
// Only this fixed-format event stream is forwarded to the service journal.
function handshakeEvent(event) {
  console.log("[g3hs] " + event);
}
const celioTxPending = [];
let celioBatchTimer = null;
const celioRxBuf = new Map();
// Celio numbers data across all cable epochs of a single server session.
// Keep an ordered window, including later ACKs behind an unresolved gap.
const DATA_WINDOW = 64;
const DATA_RETRIES = 5;
const DATA_ACK_MS = 1000;
const MAX_WAITING_BLOCKS = 384;
const dataWindow = new Map();
let dataOffline = false;
let dataFailed = false;
let dataRetries = 0;
let dataPauseTimer = null;
let dataGapTimer = null;
let dataLastLog = -Infinity;
const seenCmdUuids = new Set();
const seenSessionUuids = new Set();

// Virtual Link Cable (DS side) state
let dsId = 0;
let bridgeId = 0;
let dsPhase = "idle";     // idle -> discovered -> joined -> established
let dsLinkEpoch = 0;
// Control packets can be repeated after the next cable session has begun.
// Keep their identity across resetDsLink, but allow a later hardware reboot.
const seenControls = new Map();
let dsReadyCloseEpoch = -1;
let reconnectingFromDsEpoch = -1;
let dsExpectedSeq = 1;
const dsRxBuf = new Map();
let bridgeNextSeq = 1;
const bridgeRing = new Array(32).fill(null); // { seq, words: [w0..w3] }
const peerCmdQueue = [];  // incoming 8x u16 arrays from Celio peer
let idleHeldKeyStreak = 0;
let dsReadyClose = false;
let peerReadyClose = false;
let keepAliveOnClose = true;

// --- UDP encoding/decoding ---
function packG3Header(mtype, roomId, cid, seq) {
  const buf = Buffer.allocUnsafe(G3_HDR_LEN);
  G3_MAGIC.copy(buf, 0);
  buf.writeUInt8(G3_VER, 2);
  buf.writeUInt8(mtype, 3);
  buf.writeUInt32LE(roomId >>> 0, 4);
  buf.writeUInt16LE(cid & 0xffff, 8);
  buf.writeUInt16LE(seq & 0xffff, 10);
  return buf;
}

function packWire(type, sender, recipient, words = []) {
  const buf = Buffer.allocUnsafe(WIRE_HDR_LEN + words.length * 4);
  buf.writeUInt32LE(WIRE_MAGIC, 0);
  buf.writeUInt32LE(wireSeq++, 4);
  buf.writeUInt32LE(type >>> 0, 8);
  buf.writeUInt32LE(sender >>> 0, 12);
  buf.writeUInt32LE(recipient >>> 0, 16);
  buf.writeUInt32LE(words.length >>> 0, 20);
  for (let i = 0; i < words.length; i++) {
    buf.writeUInt32LE(words[i] >>> 0, WIRE_HDR_LEN + i * 4);
  }
  return buf;
}

function unpackWire(buf) {
  if (buf.length < WIRE_HDR_LEN) return null;
  const magic = buf.readUInt32LE(0);
  if (magic !== WIRE_MAGIC) return null;
  const seq = buf.readUInt32LE(4);
  const type = buf.readUInt32LE(8);
  const sender = buf.readUInt32LE(12);
  const recipient = buf.readUInt32LE(16);
  const length = buf.readUInt32LE(20);
  if (length > 24 || buf.length < WIRE_HDR_LEN + length * 4) return null;
  const words = new Array(length);
  for (let i = 0; i < length; i++) {
    words[i] = buf.readUInt32LE(WIRE_HDR_LEN + i * 4);
  }
  return { seq, type, sender, recipient, length, words };
}

// --- UDP socket ---
const udp = dgram.createSocket("udp4");

function sendUdpRaw(buf, target = null, done) {
  if (cfg.localPort) {
    const dst = target || dsUdpAddr;
    if (!dst) return done?.();
    udp.send(buf, dst.port, dst.address, done);
  } else {
    udp.send(buf, cfg.relayPort, cfg.relayHost, done);
  }
}

function sendWireToDs(type, recipient, words = [], done) {
  if (!bridgeId) return done?.();
  const hdr = packG3Header(MSG_DATA, cfg.udpRoom, myCid, udpSeq++);
  const wire = packWire(type, bridgeId, recipient, words);
  sendUdpRaw(Buffer.concat([hdr, wire]), null, done);
}

function chooseBridgeId() {
  // DS endpoint is always in 0x0010..0xFFFF.
  // If mySeat === 0 -> DS is Master (dsId > bridgeId), so bridgeId = 0x00000001.
  // If mySeat === 1 -> DS is Slave  (dsId < bridgeId), so bridgeId = 0x00010010.
  bridgeId = mySeat === 0 ? 0x00000001 : 0x00010010;
}

function resetDsLink(notifyLeave = false) {
  if (notifyLeave && dsId && bridgeId) {
    sendWireToDs(MT_LEAVE, dsId);
  }
  dsPhase = "idle";
  peerFrameSeen = false;
  lastJoinAt = 0;
  dsExpectedSeq = 1;
  dsRxBuf.clear();
  bridgeNextSeq = 1;
  bridgeRing.fill(null);
  peerCmdQueue.length = 0;
  idleHeldKeyStreak = 0;
  if (!dsReadyClose && !peerReadyClose) {
    if (dataWindow.size && celioPhase === "linked") failData("epoch_abort");
    if (celioPhase === "linked") {
      // The game returned to discovery before a normal 0x5fff transition.
      // A late LinkConnected ACK must not flush frames from the previous try.
      ++statusGeneration;
      celioLinkAcked = false;
      handshakeEvent("ds_restart");
    }
    keepAliveOnClose = true;
    clearCelioBatchTimer();
    celioTxPending.length = 0;
  }
}

// --- Celio helpers ---
function clearCelioBatchTimer() {
  if (celioBatchTimer) {
    clearTimeout(celioBatchTimer);
    celioBatchTimer = null;
  }
}

function packBlocks51(items) {
  const data = new Array(DATA_ARRAY_LEN).fill(0);
  for (let b = 0; b < BLOCKS_PER_PACKET; b++) {
    const off = b * SEAT_BLOCK_SIZE;
    if (b < items.length) {
      const blk = items[b].block17;
      for (let i = 0; i < SEAT_BLOCK_SIZE; i++) data[off + i] = blk[i];
    } else {
      data[off] = 0xff;
    }
  }
  return data;
}

function dataEvent(event) {
  // No room codes, credentials, addresses, command words or player identifiers.
  const first = dataWindow.keys().next().value ?? celioTxSeq;
  console.log(`[g3data] event=${event} tx=${celioTxSeq} oldest=${first} rx=${celioRxExpected} inflight=${dataWindow.size} waiting=${celioTxPending.length} gaps=${celioRxBuf.size} retries=${dataRetries} round=${dsExpectedSeq}`);
}

setInterval(() => {
  if (celioPhase === "linked" && !shuttingDown) dataEvent("summary");
}, 30000);

function cancelData() {
  clearCelioBatchTimer();
  clearTimeout(dataPauseTimer);
  clearTimeout(dataGapTimer);
  dataPauseTimer = dataGapTimer = null;
  for (const e of dataWindow.values()) clearTimeout(e.timer);
  dataWindow.clear();
  celioTxPending.length = 0;
  celioRxBuf.clear();
}

function failData(reason) {
  if (dataFailed || shuttingDown) return;
  dataEvent(reason);
  dataFailed = true;
  ++statusGeneration;
  celioLinkAcked = false;
  celioPhase = "failed";
  cancelData();
  handshakeEvent("data_failed");
}

function transmitData(e) {
  const seq = e.packet.sequence;
  if (shuttingDown || dataOffline || dataFailed || e.acked || dataWindow.get(seq) !== e) return;
  if (e.attempts > DATA_RETRIES) return failData("exhausted");
  const attempt = ++e.attempts;
  if (attempt > 1) {
    ++dataRetries;
    if (Date.now() - dataLastLog >= 1000) {
      dataLastLog = Date.now();
      dataEvent("retry");
    }
  }
  // Reuse the identical sequence and immutable payload, even after reconnect.
  celioSocket.timeout(DATA_ACK_MS).emit("deviceData", [e.packet], (err, ack) => {
    if (dataWindow.get(seq) !== e || e.acked || e.attempts !== attempt || dataOffline) return;
    if (err) {
      if (attempt > DATA_RETRIES) return failData("exhausted");
      e.timer = setTimeout(() => transmitData(e), 100 * attempt);
      return;
    }
    if (ack !== true) return failData("rejected");
    e.acked = true;
    for (const [key, entry] of dataWindow) {
      if (!entry.acked) break;
      dataWindow.delete(key);
    }
    if (seq === 0) dataEvent("first_ack");
    if (attempt > 1 && !dataWindow.size) dataEvent("recovered");
    if (celioTxPending.length && !celioBatchTimer) flushCelioTxPending();
    checkRoomTransitionClose();
  });
}

function pauseData() {
  if (shuttingDown || dataFailed || dataOffline || !celioSessionId) return;
  dataOffline = true;
  dataEvent("ws_down");
  for (const e of dataWindow.values()) clearTimeout(e.timer);
  // The reference server evicts disconnected sessions after five seconds.
  dataPauseTimer = setTimeout(() => {
    if (dataOffline) failData("resume_timeout");
  }, 5000);
}

function resumeData() {
  if (!dataOffline || dataFailed || shuttingDown) return;
  clearTimeout(dataPauseTimer);
  dataPauseTimer = null;
  dataOffline = false;
  dataEvent("ws_up");
  for (const e of [...dataWindow.values()]) if (!e.acked) transmitData(e);
  flushCelioTxPending();
  checkRoomTransitionClose();
}

function flushCelioTxPending() {
  clearCelioBatchTimer();
  if (!celioLinkAcked || celioPhase !== "linked" || dataOffline || dataFailed || shuttingDown) return;
  while (celioTxPending.length && dataWindow.size < DATA_WINDOW && !dataFailed) {
    // Never merge commands from the next cable epoch into an earlier close.
    if (dsReadyClose && celioTxPending[0].epoch > dsReadyCloseEpoch) break;
    const batch = [];
    while (batch.length < BLOCKS_PER_PACKET && celioTxPending.length) {
      const item = celioTxPending.shift();
      batch.push(item);
      if (item.isClose) break;
    }
    const packet = {sequence: celioTxSeq++, data: packBlocks51(batch)};
    const entry = {packet, attempts: 0, acked: false, timer: null};
    dataWindow.set(packet.sequence, entry);
    transmitData(entry);
  }
}

function emitCelioStatus(status) {
  const name = Object.entries(LINK_STATUS).find(([, v]) => v === status)?.[0] || `0x${status.toString(16)}`;
  const generation = ++statusGeneration;
  if (status === LINK_STATUS.LinkConnected) {
    celioLinkAcked = false;
    handshakeEvent("connecting");
  } else if (status === LINK_STATUS.LinkClosed) {
    celioLinkAcked = false;
    clearCelioBatchTimer();
    celioTxPending.length = 0;
  } else if (status === LINK_STATUS.LinkReconnecting) {
    handshakeEvent("reconnecting");
    celioLinkAcked = false;
    clearCelioBatchTimer();
    if (dsLinkEpoch <= reconnectingFromDsEpoch) celioTxPending.length = 0;
  }
  log(`[Celio ->] deviceStatus: ${name} (0x${status.toString(16)})`);
  // Celio deduplicates status notifications by UUID. Never create a new UUID
  // for an ACK retry, or the server may count LinkConnected twice.
  const pkt = { uuid: crypto.randomUUID(), linkStatus: status };
  const current = () => generation === statusGeneration && !shuttingDown;
  function attempt(n) {
    if (!current()) return;
    celioSocket.timeout(2000).emit("deviceStatus", pkt, (err, ack) => {
      if (!current()) return;
      if (err || ack !== true) {
        if (err && n < 3) {
          handshakeEvent("retry_" + name);
          setTimeout(() => attempt(n + 1), 200 * n);
        } else {
          celioPhase = "failed";
          handshakeEvent("failed_" + name);
        }
        return;
      }
      handshakeEvent("ack_" + name);
      if (status === LINK_STATUS.LinkConnected && celioPhase === "linked") {
        setTimeout(() => {
          if (!current() || celioPhase !== "linked") return;
          celioLinkAcked = true;
          handshakeEvent("linked");
          flushCelioTxPending();
        }, 80);
      } else if (status === LINK_STATUS.LinkReconnecting && celioPhase === "reconnecting") {
        celioPhase = "readyForHandshake";
        tryAdvanceHandshake();
      }
    });
  }
  attempt(1);
}

function sendWordsToCelio(words4) {
  if (celioPhase !== "linked" && celioPhase !== "awaitStartHandshake" && celioPhase !== "awaitConnect" && !(celioPhase === "reconnecting" && dsLinkEpoch > reconnectingFromDsEpoch)) return;
  // Convert 4 x u32 LE -> 8 x u16 LE
  const w16 = new Array(8);
  let nonZero = false;
  for (let i = 0; i < 4; i++) {
    const v = words4[i] >>> 0;
    w16[i * 2] = v & 0xffff;
    w16[i * 2 + 1] = (v >>> 16) & 0xffff;
    if (v !== 0) nonZero = true;
  }
  if (!nonZero) return;

  // Match OnlineLinkAdapter: collapse consecutive idle held-key frames (0xCAFE, 0x0011)
  if (w16[0] === LINKCMD_SEND_HELD_KEYS && w16[1] === LINK_KEY_CODE_EMPTY) {
    idleHeldKeyStreak++;
    if (idleHeldKeyStreak > 1) return;
  } else {
    idleHeldKeyStreak = 0;
  }

  if (w16[0] === LINKCMD_SEND_HELD_KEYS && w16[1] === LINK_KEY_CODE_EXIT_ROOM) {
    keepAliveOnClose = false;
  }
  const isClose = w16[0] === LINKCMD_READY_CLOSE_LINK;
  if (isClose) {
    dsReadyClose = true;
    dsReadyCloseEpoch = dsLinkEpoch;
    log("[Link] DS sent READY_CLOSE_LINK (0x5FFF)");
  }

  // Build 17-byte seat block; pack up to 3 blocks per 51-byte Celio packet
  const block17 = new Array(SEAT_BLOCK_SIZE);
  block17[0] = mySeat & 0xff;
  for (let i = 0; i < 8; i++) {
    block17[1 + i * 2] = w16[i] & 0xff;
    block17[2 + i * 2] = (w16[i] >>> 8) & 0xff;
  }

  if (celioTxPending.length >= MAX_WAITING_BLOCKS) return failData("queue_full");
  celioTxPending.push({ block17, isClose, epoch: dsLinkEpoch });

  const waitingForPeerClose = dsReadyClose && dsReadyCloseEpoch >= 0 && dsLinkEpoch > dsReadyCloseEpoch;
  if (!celioLinkAcked || waitingForPeerClose) {
    checkRoomTransitionClose();
    return;
  }

  const isBulkOrKey = w16[0] === LINKCMD_CONT_BLOCK || w16[0] === LINKCMD_SEND_HELD_KEYS;
  if (celioTxPending.length >= BLOCKS_PER_PACKET || !isBulkOrKey) {
    flushCelioTxPending();
  } else if (!celioBatchTimer) {
    celioBatchTimer = setTimeout(() => {
      celioBatchTimer = null;
      flushCelioTxPending();
    }, 35);
  }

  if (!isClose) checkRoomTransitionClose();
}

function checkRoomTransitionClose() {
  if (!dsReadyClose || !peerReadyClose) return;
  // An ACK for 0x5fff alone does not prove all preceding data arrived.
  if (dataFailed || dataOffline || dataWindow.size ||
      celioTxPending.some(item => item.epoch <= dsReadyCloseEpoch)) return;
  log(`[Link] Both sides sent 0x5FFF (keepAlive=${keepAliveOnClose}). Preparing reconnect...`);
  dsReadyClose = false;
  peerReadyClose = false;
  if (!keepAliveOnClose) {
    emitCelioStatus(LINK_STATUS.LinkClosed);
    celioPhase = "closed";
    return;
  }
  reconnectingFromDsEpoch = dsReadyCloseEpoch >= 0 ? dsReadyCloseEpoch : dsLinkEpoch;
  dsReadyCloseEpoch = -1;
  celioPhase = "reconnecting";
  emitCelioStatus(LINK_STATUS.LinkReconnecting);
}

// --- DS frame pacing & retransmit ---
function sendBridgeFrame(seq, isReply = false) {
  const slot = seq & 31;
  let entry = bridgeRing[slot];
  if (!entry || entry.seq !== seq) {
    const cmd = peerCmdQueue.shift();
    const w4 = [0, 0, 0, 0];
    if (cmd) {
      for (let i = 0; i < 4; i++) {
        w4[i] = ((cmd[i * 2] & 0xffff) | ((cmd[i * 2 + 1] & 0xffff) << 16)) >>> 0;
      }
      vlog(`[Celio -> DS] seq=${seq} words=${cmd.map(x => x.toString(16).padStart(4, "0")).join(" ")}`);
    }
    entry = { seq, words: w4 };
    bridgeRing[slot] = entry;
  }

  const headerSeq = isReply ? ((seq | 0x80000000) >>> 0) : (seq >>> 0);
  const prev = seq > 1 ? bridgeRing[(seq - 1) & 31] : null;
  if (!isReply && prev && prev.seq === seq - 1) {
    sendWireToDs(MT_PAYLOAD, dsId, [headerSeq, ...entry.words, ...prev.words]);
  } else {
    sendWireToDs(MT_PAYLOAD, dsId, [headerSeq, ...entry.words]);
  }
}

function advanceDsRx() {
  if (dsRxBuf.size > 0 && !dsRxBuf.has(dsExpectedSeq)) {
    let maxSeq = dsExpectedSeq;
    let minSeq = Infinity;
    for (const k of dsRxBuf.keys()) {
      if (k > maxSeq) maxSeq = k;
      if (k < minSeq) minSeq = k;
    }
    if (maxSeq - dsExpectedSeq > 16) {
      vlog(`[UDP] Skipped lost DS frames ${dsExpectedSeq}..${minSeq - 1}`);
      dsExpectedSeq = minSeq;
    }
  }
  while (dsRxBuf.has(dsExpectedSeq)) {
    const w4 = dsRxBuf.get(dsExpectedSeq);
    dsRxBuf.delete(dsExpectedSeq);
    sendWordsToCelio(w4);
    dsExpectedSeq++;
  }
}

function inviteDsMaster() {
  // StartHandshake is Celio's barrier for BOTH players. Waiting for
  // LinkConnected here would deadlock: that requires the player's A press.
  if (mySeat !== 0 || celioPhase !== "awaitConnect" || dsPhase !== "discovered") return;
  const now = Date.now();
  if (now - lastAdvAt > 2000 || now - lastJoinAt < 120) return;
  lastJoinAt = now;
  sendWireToDs(MT_JOIN, dsId);
}

function tryAdvanceHandshake() {
  if (mySeat === null) return;
  if (celioPhase === "awaitSettings") return;

  // Send HandshakeReceived once Celio is ready and DS has appeared
  const dsReadyForNext = dsPhase !== "idle" && (reconnectingFromDsEpoch === -1 || dsPhase === "discovered" || dsPhase === "joined" || dsLinkEpoch > reconnectingFromDsEpoch);
  if (celioPhase === "readyForHandshake" && dsReadyForNext) {
    celioPhase = "awaitStartHandshake";
    handshakeEvent("waiting_console");
    emitCelioStatus(LINK_STATUS.HandshakeReceived);
  }

  // If DS is Master (seat 0): once DS sent RSGO (dsPhase === 'established') AND Celio gave StartHandshake
  if (mySeat === 0 && celioPhase === "awaitConnect" && dsPhase === "established") {
    celioPhase = "linked";
    emitCelioStatus(LINK_STATUS.LinkConnected);
  }

  // If DS is Slave (seat 1): once Celio gave ConnectLink AND DS is joined
  if (mySeat === 1 && celioPhase === "gotConnectLink" && dsPhase === "joined") {
    dsPhase = "established";
    dsLinkEpoch++;
    celioPhase = "linked";
    log("[DS ->] Sending RSGO to DS (Slave)...");
    sendWireToDs(MT_PAYLOAD, dsId, [RS_GO_MAGIC]);
    emitCelioStatus(LINK_STATUS.LinkConnected);
  }
}

// --- Handle incoming UDP from DS ---
function handleWireFromDs(wire) {
  if (shuttingDown || dataFailed) return;
  if (!wire.sender || wire.sender === bridgeId) return;
  if (wire.recipient && wire.recipient !== bridgeId) return;
  // Do not interpret a late discovery/leave datagram as a fresh game restart.
  // Payloads still use the full reorder window, including piggyback recovery.
  if (wire.seq) {
    const now = Date.now();
    const older = wire.sender === dsId && lastDsSeq && now - lastDsAt < 2000 &&
      ((wire.seq - lastDsSeq) | 0) <= 0;
    if (older && (wire.type === MT_ADV || wire.type === MT_LEAVE ||
        wire.type === MT_JOINED || wire.type === MT_JOIN ||
        (wire.type === MT_PAYLOAD && wire.length === 1 && wire.words[0] === RS_GO_MAGIC))) return;
    if (!older && (wire.sender === dsId || wire.type === MT_ADV)) {
      lastDsSeq = wire.seq;
      lastDsAt = now;
    }
  }
  if (wire.seq && (wire.type === MT_ADV || wire.type === MT_LEAVE ||
      (wire.type === MT_PAYLOAD && wire.length === 1 && wire.words[0] === RS_GO_MAGIC))) {
    const key = wire.sender + ":" + wire.type + ":" + wire.seq;
    const now = Date.now();
    if (now - (seenControls.get(key) ?? 0) < 2000) return;
    seenControls.delete(key);
    seenControls.set(key, now);
    if (seenControls.size > 64) seenControls.delete(seenControls.keys().next().value);
  }

  if (wire.type === MT_ADV && wire.length === 2 && wire.words[0] === RS_ADV_MAGIC) {
    lastAdvAt = Date.now();
    if (dsId !== wire.sender) {
      log(`[DS] Discovered GBARunner3 Virtual Cable console id=0x${wire.sender.toString(16)}`);
      dsId = wire.sender;
    }
    // The DS only advertises while it has no peer. A fresh advertisement
    // after Joined means it backed out before A and its Leave may have been lost.
    if (dsPhase === "joined") {
      dsPhase = "discovered";
      lastJoinAt = 0;
      handshakeEvent("starting_link");
    }
    if (dsPhase === "established" || dsPhase === "idle") {
      if (dsPhase === "established") {
        log("[DS] Console re-entered RSLK wait state (room transition / restart)");
        resetDsLink(false);
      }
      dsPhase = "discovered";
      if (celioPhase === "linked" && !dsReadyClose && !peerReadyClose) {
        celioPhase = "readyForHandshake";
      }
      handshakeEvent("ds_found");
      tryAdvanceHandshake();
    }
    inviteDsMaster();
    return;
  }

  if (wire.type === MT_JOIN && mySeat === 1 && wire.recipient === bridgeId) {
    if (celioPhase === "linked" && wire.sender === dsId && dsPhase === "established" && dsExpectedSeq === 1) {
      sendWireToDs(MT_JOINED, dsId);
      return;
    }
    if (celioPhase !== "awaitConnect" && celioPhase !== "gotConnectLink") return;
    dsId = wire.sender;
    if (dsPhase !== "established") {
      if (dsPhase !== "joined") handshakeEvent("wait_master");
      dsPhase = "joined";
      log(`[DS] Received Join from DS (0x${dsId.toString(16)}), sending Joined (Bridge=Master, DS=Slave)`);
      sendWireToDs(MT_JOINED, dsId);
      tryAdvanceHandshake();
    }
    return;
  }

  if (wire.type === MT_JOINED && mySeat === 0 && wire.recipient === bridgeId) {
    if (celioPhase === "awaitConnect" && dsPhase === "discovered" && lastJoinAt && wire.sender === dsId) {
      dsPhase = "joined";
      handshakeEvent("confirm");
      log(`[DS] Received Joined from DS (0x${dsId.toString(16)}) (DS=Master, Bridge=Slave)`);
      tryAdvanceHandshake();
    }
    return;
  }

  if (wire.type === MT_PAYLOAD && wire.sender === dsId && wire.recipient === bridgeId) {
    if (dsPhase !== "established" && !(mySeat === 0 && celioPhase === "awaitConnect" && lastJoinAt)) return;
    if (wire.length === 1 && wire.words[0] === RS_GO_MAGIC) {
      if (dsPhase !== "established") {
        dsPhase = "established";
        dsLinkEpoch++;
        dsExpectedSeq = 1;
        bridgeNextSeq = 1;
        log("[DS] Received RSGO from DS Master -> Link established on DS side");
        tryAdvanceHandshake();
      }
      return;
    }
    if (wire.length === 5 || wire.length === 9) {
      const rawSeq = wire.words[0] >>> 0;
      const isReply = (rawSeq & 0x80000000) !== 0;
      const seq = rawSeq & 0x7fffffff;
      if (!seq || seq - dsExpectedSeq >= bridgeRing.length) return;
      if (dsExpectedSeq === 1 && dsRxBuf.size === 0) handshakeEvent("ds_first_frame");
      // Capture this before draining the receive window. The newly sent
      // frames (including frames unblocked by a gap fill) are not retries.
      const wasSent = seq < bridgeNextSeq;
      if (dsPhase !== "established" && seq >= 1 && seq <= 16) {
        dsPhase = "established";
        dsLinkEpoch++;
        dsExpectedSeq = 1;
        bridgeNextSeq = 1;
        tryAdvanceHandshake();
      }
      if (dsPhase !== "established") return;

      // Piggyback recovery for seq - 1
      if (wire.length === 9 && seq > 1) {
        const prevSeq = seq - 1;
        if (prevSeq >= dsExpectedSeq && !dsRxBuf.has(prevSeq)) {
          dsRxBuf.set(prevSeq, wire.words.slice(5, 9));
        }
      }
      if (seq >= dsExpectedSeq && !dsRxBuf.has(seq)) {
        dsRxBuf.set(seq, wire.words.slice(1, 5));
      }
      advanceDsRx();

      // Only advance bridgeNextSeq up to dsExpectedSeq - 1 so missing DS frames trigger DS retransmit!
      if (celioPhase === "linked" || celioPhase === "reconnecting") {
        while (bridgeNextSeq < dsExpectedSeq) {
          sendBridgeFrame(bridgeNextSeq, false);
          bridgeNextSeq++;
        }
        // If DS is retransmitting an older seq, reply from ring buffer
        if (!isReply && wasSent) {
          const ringEntry = bridgeRing[seq & 31];
          if (ringEntry && ringEntry.seq === seq) {
            sendBridgeFrame(seq, true);
          }
        }
      }
    }
    return;
  }

  if (wire.type === MT_LEAVE && wire.sender === dsId) {
    log("[DS] Received Leave from DS");
    resetDsLink(false);
    handshakeEvent("ds_leave");
  }
}

udp.on("message", (msg, rinfo) => {
  if (msg.length < G3_HDR_LEN) return;
  if (msg[0] !== 0x47 || msg[1] !== 0x33 || msg[2] !== G3_VER) return;
  const mtype = msg[3];
  const roomId = msg.readUInt32LE(4);
  const cid = msg.readUInt16LE(8);
  const seq = msg.readUInt16LE(10);
  if (roomId !== cfg.udpRoom) return;

  if (cfg.localPort) {
    dsUdpAddr = { address: rinfo.address, port: rinfo.port };
    if (mtype === MSG_ECHO_REQ) {
      const ack = Buffer.concat([packG3Header(MSG_ECHO_ACK, roomId, cid, seq), Buffer.from([2]), msg.subarray(G3_HDR_LEN)]);
      sendUdpRaw(ack, dsUdpAddr);
      return;
    }
    if (mtype === MSG_PING) {
      const pong = Buffer.concat([packG3Header(MSG_PONG, roomId, cid, seq), Buffer.from([2])]);
      sendUdpRaw(pong, dsUdpAddr);
      return;
    }
  }

  if (mtype === MSG_DATA && cid !== myCid) {
    const wire = unpackWire(msg.subarray(G3_HDR_LEN));
    if (wire) handleWireFromDs(wire);
  }
});

// --- Periodic timers for UDP keepalive & Master advertisement ---
setInterval(() => {
  if (!cfg.localPort) {
    sendUdpRaw(packG3Header(MSG_PING, cfg.udpRoom, myCid, udpSeq++));
  }
}, 3000);

setInterval(() => {
  inviteDsMaster();
  // When Bridge is Seat 1 (DS is Slave), broadcast RSLK while waiting for DS to Join
  if (mySeat === 1 && bridgeId && (celioPhase === "awaitConnect" || celioPhase === "gotConnectLink")
      && (dsPhase === "idle" || dsPhase === "discovered")) {
    sendWireToDs(MT_ADV, 0, [RS_ADV_MAGIC, 2]);
  }
  // Keep re-sending RSGO if DS hasn't sent seq=1 yet
  if (mySeat === 1 && celioPhase === "linked" && dsPhase === "established" && dsExpectedSeq === 1 && dsId) {
    sendWireToDs(MT_PAYLOAD, dsId, [RS_GO_MAGIC]);
  }
}, 150);

// --- Connect to Celio Server ---
function startCelio() {
  const clientId = crypto.randomUUID();
  log(`[Celio] Connecting to ${cfg.celioUrl} (clientId=${clientId.slice(0, 8)}...)`);

  celioSocket = io(cfg.celioUrl, {
    transports: ["websocket"],
    auth: { clientId },
    reconnectionAttempts: 10,
    reconnectionDelay: 200,
    timeout: 5000,
  });

  celioSocket.on("disconnect", pauseData);
  celioSocket.on("connect", () => {
    if (celioSessionId) {
      log(`[Celio] WebSocket reconnected (keeping session ${celioSessionId})`);
      resumeData();
      return;
    }
    log("[Celio] WebSocket connected!");
    if (cfg.celioRoom) {
      log(`[Celio] Joining room ${cfg.celioRoom}...`);
      celioSocket.emit("sessionJoin", cfg.celioRoom, (res) => {
        if (res?.variant === "Ok") {
          celioSessionId = res.value.id;
          if (celioPhase === "init") celioPhase = "inRoom";
          log(`[Celio] Joined room ${celioSessionId} (full=${res.value.full})`);
        } else {
          log("[Celio] sessionJoin failed:", JSON.stringify(res));
          process.exit(1);
        }
      });
    } else {
      log("[Celio] Creating new 2-player room...");
      celioSocket.emit("sessionCreate", 2, (res) => {
        if (res?.variant === "Ok") {
          celioSessionId = res.value.id;
          if (celioPhase === "init") celioPhase = "inRoom";
          log(`================================================`);
          log(`  CELIO ROOM CODE: ${celioSessionId}`);
          log(`  Open https://celi0.link -> Join Room ${celioSessionId}`);
          log(`================================================`);
        } else {
          log("[Celio] sessionCreate failed:", JSON.stringify(res));
          process.exit(1);
        }
      });
    }
  });

  celioSocket.on("connect_error", (err) => {
    log("[Celio] Connection error:", err.message);
  });

  celioSocket.on("partyReady", (data, ack) => {
    if (typeof ack === "function") ack(true);
    if (dataFailed) return;
    if (data?.uuid && seenSessionUuids.has(data.uuid)) return;
    if (data?.uuid) seenSessionUuids.add(data.uuid);
    log("[Celio] Party ready (2/2 players in room)! Requesting PlayerSettings...");
    handshakeEvent("party_ready");
    celioPhase = "awaitSettings";
    emitCelioStatus(LINK_STATUS.AwaitMode);
  });

  celioSocket.on("partyNotReady", (data, ack) => {
    if (typeof ack === "function") ack(true);
    if (dataFailed) return;
    if (dataWindow.size || celioTxPending.length || celioRxBuf.size) return failData("peer_left");
    cancelData();
    log("[Celio] Partner left / party not ready");
    ++statusGeneration;
    celioPhase = "inRoom";
    celioLinkAcked = false;
    dsReadyClose = peerReadyClose = false;
    dsReadyCloseEpoch = reconnectingFromDsEpoch = -1;
    resetDsLink(true);
    mySeat = null;
    bridgeId = 0;
    handshakeEvent("waiting_peer");
  });

  celioSocket.on("sessionClose", (data, ack) => {
    if (typeof ack === "function") ack(true);
    log("[Celio] Session closed by server.");
    shutdownCleanly();
  });

  celioSocket.on("deviceCommand", (cmdPkt, ack) => {
    if (typeof ack === "function") ack(true);
    if (dataFailed) return;
    if (!cmdPkt || seenCmdUuids.has(cmdPkt.uuid)) return;
    seenCmdUuids.add(cmdPkt.uuid);

    switch (cmdPkt.command) {
      case CMD_TYPE.PlayerSettings:
        if (celioPhase !== "awaitSettings") break;
        ++statusGeneration;
        handshakeEvent("settings");
        playerCount = cmdPkt.args?.playerCount ?? 2;
        mySeat = cmdPkt.args?.playerIndex ?? 0;
        chooseBridgeId();
        log(`[Celio <-] PlayerSettings: playerCount=${playerCount}, mySeat=${mySeat} (${mySeat === 0 ? "DS=Master" : "DS=Slave"}, bridgeId=0x${bridgeId.toString(16)})`);
        celioPhase = "readyForHandshake";
        tryAdvanceHandshake();
        break;

      case CMD_TYPE.StartHandshake:
        if (celioPhase !== "awaitStartHandshake") break;
        ++statusGeneration;
        log("[Celio <-] StartHandshake (0x12)");
        celioPhase = "awaitConnect";
        handshakeEvent("starting_link");
        inviteDsMaster();
        tryAdvanceHandshake();
        break;

      case CMD_TYPE.ConnectLink:
        if (mySeat !== 1 || celioPhase !== "awaitConnect") break;
        log("[Celio <-] ConnectLink (0x13)");
        celioPhase = "gotConnectLink";
        tryAdvanceHandshake();
        break;

      default:
        log("[Celio <-] Unknown command:", cmdPkt);
    }
  });

  celioSocket.on("deviceData", (packets, ack) => {
    if (typeof ack === "function") ack(true);
    if (dataFailed || !Array.isArray(packets)) return;
    for (const pkt of packets) {
      if (pkt.sequence < celioRxExpected || celioRxBuf.has(pkt.sequence)) continue;
      if (celioRxBuf.size >= 512) return failData("rx_full");
      celioRxBuf.set(pkt.sequence, pkt.data);
    }
    while (celioRxBuf.has(celioRxExpected)) {
      const data = celioRxBuf.get(celioRxExpected);
      celioRxBuf.delete(celioRxExpected);
      celioRxExpected++;

      // Unpack up to 3 x 17-byte blocks
      for (let off = 0; off + SEAT_BLOCK_SIZE <= data.length; off += SEAT_BLOCK_SIZE) {
        const seat = data[off];
        if (seat === mySeat || seat === 0xff || seat >= playerCount) continue;
        const words = new Array(8);
        let nonZero = false;
        for (let i = 0; i < 8; i++) {
          words[i] = (data[off + 1 + i * 2] & 0xff) | ((data[off + 2 + i * 2] & 0xff) << 8);
          if (words[i] !== 0) nonZero = true;
        }
        if (!nonZero) continue;
        if (!peerFrameSeen) {
          peerFrameSeen = true;
          handshakeEvent("peer_first_frame");
        }
        if (words[0] === LINKCMD_SEND_HELD_KEYS && words[1] === LINK_KEY_CODE_EXIT_ROOM) {
          keepAliveOnClose = false;
        }
        if (words[0] === LINKCMD_READY_CLOSE_LINK) {
          peerReadyClose = true;
          log("[Link] Celio peer sent READY_CLOSE_LINK (0x5FFF)");
          if (dsPhase === "established" && (dsReadyCloseEpoch === -1 || dsLinkEpoch <= dsReadyCloseEpoch)) {
            peerCmdQueue.push(words);
          }
        } else {
          peerCmdQueue.push(words);
        }
        checkRoomTransitionClose();
      }
    }
    if (!celioRxBuf.size) {
      clearTimeout(dataGapTimer);
      dataGapTimer = null;
    } else if (!dataGapTimer) {
      dataGapTimer = setTimeout(() => {
        if (celioRxBuf.size) dataEvent("rx_gap");
      }, 1500);
    }
  });
}

// --- Start ---
if (cfg.localPort) {
  udp.bind(cfg.localPort, "0.0.0.0", () => {
    log(`[UDP] Local bridge listening on 0.0.0.0:${cfg.localPort} (room=${cfg.udpRoom})`);
    startCelio();
  });
} else {
  udp.bind(0, () => {
    log(`[UDP] Connected to relay ${cfg.relayHost}:${cfg.relayPort} (room=${cfg.udpRoom}, cid=0x${myCid.toString(16)})`);
    sendUdpRaw(packG3Header(MSG_PING, cfg.udpRoom, myCid, udpSeq++));
    startCelio();
  });
}

let shuttingDown = false;
function shutdownCleanly() {
  if (shuttingDown) return;
  shuttingDown = true;
  cancelData();
  log("Shutting down...");
  if (celioSocket?.connected) {
    celioSocket.emit("sessionLeft");
    celioSocket.disconnect();
  }
  // udp.send can still be resolving the host when close() is called.
  // Wait for send completion before closing, with a bounded shutdown.
  setTimeout(() => process.exit(0), 500).unref();
  const close = err => {
    if (err) log("[UDP] Leave send failed:", err.code);
    try { udp.close(() => process.exit(0)); } catch { process.exit(0); }
  };
  if (dsId && bridgeId) sendWireToDs(MT_LEAVE, dsId, [], close);
  else close();
}

process.on("SIGINT", shutdownCleanly);
process.on("SIGTERM", shutdownCleanly);
