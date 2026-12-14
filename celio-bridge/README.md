# GBARunner3 UDP ↔ Celio Bridge

A lightweight Node.js bridge that connects a **stock Nintendo DS / DS Lite / 3DS** running **GBARunner3 v1.4** (native DS Wi-Fi Virtual Link Cable, `L+R+Y`) to any **Celio** online room ([celi0.link](https://celi0.link), GB-Link real GBA hardware, Switch LDN, or browser mGBA) — with **no ESP32 hardware** and **no changes to the `.nds` binary**.

一个轻量级 Node.js 协议桥接脚本，让运行 **GBARunner3 v1.4**（原生 DS Wi-Fi 虚拟联机线 `L+R+Y`）的**纯原版 NDSL / 3DS** 直接接入 **Celio** 联机生态（[celi0.link](https://celi0.link) 网页 mGBA、GB-Link 真 GBA 实机、Switch LDN 等），**无需 ESP32 硬件，无需修改 `.nds`**。

## Verified Status / 实机验证状态

- End-to-end **Gen 3 Pokémon Trade** verified on real NDSL hardware (`Seat 0 / Master`) ↔ `celi0.link` (`Seat 1 / Slave`):
  - Cable Club entry, room walking, trade table seating, `0x5FFF` room-transition reconnect, 200-byte party exchange, trade animation, and save completion.
- Supports both **UDP Relay mode** (`--relay`, connecting through your `gbr3_relay.py` server) and **LAN direct mode** (`--local`, listening directly on UDP `37373`).

- A DS Lite and a physical GBA using GB-Link also completed a trade over the internet. Both players saved successfully. Thanks to Coltin for testing.
- **Battles are experimental.** A hardware test recovered from three short WebSocket interruptions. A later disconnect exceeded the five-second recovery window and ended the session.

实机 NDSL 与通过 GB-Link 接入的 GBA 已完成公网交换，双方正常保存。感谢 Coltin 协助测试。对战仍在测试中，短暂断线有机会恢复，长时间断线仍可能导致通信错误。

## Connection recovery / 断线恢复

The bridge waits for Celio’s `StartHandshake` before pairing with the DS. Status retries reuse the original UUID. Unacknowledged game data keeps its original sequence and contents for up to five retries. Room transitions wait for pending acknowledgements.

Keep the game open during a brief disconnect. If you see `resume_timeout` or `data_failed`, end the in-game link, stop the bridge with Ctrl+C and start a fresh room. A new socket alone cannot restore an expired session. Share only redacted logs. Verbose output can include room codes and network addresses.

桥接收到 Celio 的握手信号后才与掌机配对。游戏数据未获确认时沿用原序号和内容，最多补发五次。短暂断线时保持游戏开启。出现 `resume_timeout` 或 `data_failed` 后，请结束游戏内联机，按 Ctrl+C 停止桥接，再重新开房。分享日志前请遮盖房号和网络地址。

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
npm ci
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

## Local tests / 本地测试

Run from `celio-bridge/` after installing dependencies. Tests use simulated peers and loopback sockets. No public room is created.

在桥接目录安装依赖后执行以下命令。测试仅使用模拟端和本机回环，不创建公网房间。

```sh
npm test
```

## Credits / 致谢

- Based on the open-source [Celio](https://github.com/Celio-Link) protocol by Essometer & the GB-Link community.
- Inspired by cross-ecosystem DS ↔ Celio testing with [ColtinDS/GBARunner-3-Celio](https://github.com/ColtinDS/GBARunner-3-Celio).
