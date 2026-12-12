# GBARunner3 UDP ↔ Celio Bridge

A lightweight Node.js bridge that connects a **stock Nintendo DS / DS Lite / 3DS** running **GBARunner3 v1.4** (native DS Wi-Fi Virtual Link Cable, `L+R+Y`) to any **Celio** online room ([celi0.link](https://celi0.link), GB-Link real GBA hardware, Switch LDN, or browser mGBA) — with **no ESP32 hardware** and **no changes to the `.nds` binary**.

一个轻量级 Node.js 协议桥接脚本，让运行 **GBARunner3 v1.4**（原生 DS Wi-Fi 虚拟联机线 `L+R+Y`）的**纯原版 NDSL / 3DS** 直接接入 **Celio** 联机生态（[celi0.link](https://celi0.link) 网页 mGBA、GB-Link 真 GBA 实机、Switch LDN 等），**无需 ESP32 硬件，无需修改 `.nds`**。

## Verified Status / 实机验证状态

- End-to-end **Gen 3 Pokémon Trade** verified on real NDSL hardware (`Seat 0 / Master`) ↔ `celi0.link` (`Seat 1 / Slave`):
  - Cable Club entry, room walking, trade table seating, `0x5FFF` room-transition reconnect, 200-byte party exchange, trade animation, and save completion.
- Supports both **UDP Relay mode** (`--relay`, connecting through your `gbr3_relay.py` server) and **LAN direct mode** (`--local`, listening directly on UDP `37373`).

## Key Features / 核心特性

- **3-in-1 Celio Packet Packing**: Packs up to 3 × 17-byte seat blocks per 51-byte Celio `deviceData` frame during bulk transfers (`0x8888`) and held-key bursts (`0xCAFE`), reducing packet overhead by up to 3x.
- **Lossless DS Retransmit Pacing**: Holds back `bridgeNextSeq` until frames arrive in order (`dsExpectedSeq`), triggering automatic GBARunner3 retransmission on UDP packet loss.
- **Epoch-Aware `0x5FFF` Room-Transition Reconnect**: Separates Celio room-level state (`sequence`, `seat`, `LinkReconnecting`) from DS link resets so room/trade-animation transitions survive high-latency links.
- **WebSocket Session Keepalive**: Preserves the active Celio room code on transient Socket.IO reconnects.

## Quick Start / 快速上手

### 1. Install Dependencies / 安装依赖

Requires **Node.js 18+**.

```bash
cd celio-bridge
npm install
```

### 2. Run the Bridge / 启动桥接

**Option A — Via your GBARunner3 UDP Relay (Recommended / 推荐，走公网中继):**

```bash
node celio_udp_bridge.mjs --relay <RELAY_HOST>:37373 --room 1234 -v
```

**Option B — Direct LAN Mode (No cloud relay / 局域网直连，DS 与电脑需在同一局域网):**

Point `server=` in your DS SD card's `_gba/wifi.ini` to your computer's LAN IP, then run:

```bash
node celio_udp_bridge.mjs --local --room 1234 -v
```

**Join an Existing Celio Room / 加入已有 Celio 4 位房间号:**

Add `--celio-room <4-DIGIT>` (omit it to create a new 2-player room and print the room code).

### 3. Link Up / 开始联机

1. Open [https://celi0.link](https://celi0.link) (or any Celio-compatible device) and enter the 4-digit `CELIO ROOM CODE` printed by the bridge.
2. On your DS / DS Lite / 3DS running GBARunner3 v1.4, press `L+R+Y` to enable Virtual Link Cable, then talk to the 2nd-floor Pokémon Center Cable Club receptionist.

## Credits / 致谢

- Based on the open-source [Celio](https://github.com/Celio-Link) protocol by Essometer & the GB-Link community.
- Inspired by cross-ecosystem DS ↔ Celio testing with [ColtinDS/GBARunner-3-Celio](https://github.com/ColtinDS/GBARunner-3-Celio).
