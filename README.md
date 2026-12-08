# GBARunner3 v1.4 — Native DS Wi-Fi Local & Online Multiplayer

[中文说明](#中文说明) | [English](#english)

---

<a id="english"></a>
## English

Built on Gericom's **GBARunner3** and Wokann's Patch / Save baseline, **v1.4** adds **native DS Wi-Fi online multiplayer over a public UDP relay** while keeping **zero-hardware local DS-to-DS multiplayer** (`v1.3`) intact.

No ESP32, no PC bridge, no cables — just a Nintendo DS Lite (Slot-2 cartridge or flashcart) or 3DS (TWiLight Menu++) connected directly to a 2.4 GHz open/WEP phone hotspot.

### Highlights
- **Zero External Hardware**: Runs native DS Wi-Fi + IP/UDP directly inside GBARunner3 ARM7/ARM9.
- **Dual Link Modes**:
  - `L + R + X`: **GBA Wireless Adapter (RFU)** (Union Room / Emerald / FireRed / LeafGreen).
  - `L + R + Y`: **Virtual Link Cable** (Cable Club trades & battles across Gen 3 Ruby / Sapphire / Emerald / FireRed / LeafGreen).
- **Online & Local Seamless Toggle**:
  - `L + R + Select`: Toggle between **Online UDP Relay** and **Local Face-to-Face DS Wi-Fi** (blue border confirms local mode).
- **Single-Player Baseline Preserved**: A20 audio, H1 display/window DMA fixes, soft reset (`A + B + Start + Select`), and 3-state Slot-2 RTC fallback.

### Release Files
- `GBARunner3_slot2patch1.4.nds`: NDSL / Slot-2 cartridge Patch build.
- `GBARunner3_v1.4_save.nds`: 3DS / TWiLight Menu++ / SD Save build.
- `gbr3_relay.py`: Zero-dependency Python 3 UDP relay server (self-host on any VPS).
- `wifi.ini.example`: Example SD card config (`/_gba/wifi.ini`).
- `GBARunner3-v1.4-source.tar.gz`: Clean Patch & Save source trees + relay script.
- `CHANGELOG.md`, `RELEASE_NOTES.md`, `SHA256SUMS.txt`.

> This repository/release does **not** include any game ROMs, BIOS files, saves, or translation patches. Please back up your saves before testing.

### Quick Start Without Translation Patches (Retail ROMs / Carts)
- **Use the Save build (`GBARunner3_v1.4_save.nds`)**, **not** the `slot2patch` build (`slot2patch` intentionally halts if no matching `.patch` file exists in `/_gba/titles/`).
- Rename `GBARunner3_v1.4_save.nds` to `GBARunner3.nds` and place it in `/_nds/TWiLightMenu/emulators/` on your SD card, then launch your unmodified `.gba` ROM directly from TWiLight Menu++ (3DS, DSi, or DS Lite flashcart).
- **Using a real Slot-2 GBA cartridge on DS Lite?** Keep a matching unmodified `.gba` ROM on the SD card, insert your retail cartridge into Slot-2, and launch via the Save build — it automatically detects the matching Game ID and reads/writes your **real cartridge save and RTC** directly.

### Online Setup (`/_gba/wifi.ini`)
Copy `wifi.ini.example` to `/_gba/wifi.ini` on your SD card (pure ASCII only, no non-ASCII comments):

```ini
online=1
ssid=YourHotspotName
server=YOUR_RELAY_IP
port=37373
room=1234
```

- Set `online=0` for normal single-player play (no Wi-Fi scan on boot); press `L + R + Select` anytime to switch into online mode.
- **Hotspot note**: DS Lite hardware only supports 2.4 GHz open (no password) or WEP Wi-Fi networks.
- **Connection status border colors**: **Magenta** (scanning SSID) → **Orange** (auth/assoc) → **Yellow** (DHCP/ARP) → **White** (relay handshake) → **Green / Cyan** (ready, fades out automatically after 4 s).

### Self-Hosting the UDP Relay
Run `gbr3_relay.py` on any machine with a public IPv4 address (open UDP port `37373`):

```bash
python3 gbr3_relay.py --host 0.0.0.0 --port 37373 -v
```

Quick self-test from another machine:

```bash
python3 gbr3_relay.py --test YOUR_RELAY_IP --port 37373 --room 1234
```

### Verification Scope
Verified on real hardware (NDSL Slot-2 Patch + 3DS Save over phone hotspots + public UDP relay):
- Online Wireless Adapter (`L + R + X`) Union Room entry & Pokémon trade.
- Online Virtual Link Cable (`L + R + Y`) 4 consecutive Pokémon trades (0 failures) and smooth movement.
- Local face-to-face mode (`online=0` / `L + R + Select`) regression preserved.

Not every game revision, cross-language pair, or 3-state RTC edge case has been exhaustively tested on real hardware—always test on backed-up saves.

### Credits & Licensing
- **GBARunner3**: Gericom
- **Patch / Save baseline**: Wokann (卧看微尘)
- **DS Wi-Fi init reference**: BlocksDS DSWifi (original MIT license and author notices preserved in source)
- All upstream copyright and license headers are preserved in the source archive.

---

<a id="中文说明"></a>
## 中文说明

基于 Gericom 的 **GBARunner3** 与卧看微尘（Wokann）的 Patch / Save 基线，**v1.4** 在完整保留 v1.3 **本地面对面直连**的基础上，新增了 **NDSL / 3DS 原生 Wi-Fi 手机热点直连公网 UDP 远程联机**——无需 ESP32、无需电脑桥接、无需联机线。

### 文件说明
- `GBARunner3_slot2patch1.4.nds`：NDSL / Slot-2 正版卡补丁版（Patch）。
- `GBARunner3_v1.4_save.nds`：3DS / TWiLight Menu++ / SD 存档版（Save）。
- `gbr3_relay.py`：零依赖 Python 3 公网 UDP 中继服务端（支持一键自建）。
- `wifi.ini.example`：SD 卡在线配置模板（复制到 `/_gba/wifi.ini` 使用）。
- `GBARunner3-v1.4-source.tar.gz`：干净脱敏的 Patch / Save 两套源码与中继脚本。
- 详细更新记录见 `CHANGELOG.md`，文件校验值见 `SHA256SUMS.txt`。

> 本发布包**不包含**任何游戏 ROM、BIOS、存档或汉化补丁，测试前请务必备份存档。

### 快捷键
- `L + R + X`：开启 / 关闭 **无线适配器（RFU）**（绿框；红框为关闭）
- `L + R + Y`：开启 / 关闭 **虚拟连线（Link Cable）**（青框；红框为关闭）
- `L + R + Select`：切换 **远程在线 / 本地面对面** 模式（蓝框表示切回本地模式）

### 在线联机配置（`/_gba/wifi.ini`）
在 SD 卡根目录创建 `/_gba/wifi.ini`（仅限纯 ASCII 字符，不要写中文注释）：

```ini
online=1
ssid=YourHotspotName
server=YOUR_RELAY_IP
port=37373
room=1234
```

- 平时单机游玩可将 `online=0`（开机不扫 Wi-Fi、不亮粉框），需要远程联机时按 `L + R + Select` 切换开启。
- NDSL 硬件仅支持 2.4 GHz 无密码（开放）或 WEP 热点。
- 联网进度边框色：**粉**（扫描热点）→ **橙**（认证关联）→ **黄**（DHCP/ARP）→ **白**（中继握手）→ **绿 / 青**（就绪，保持 4 秒后自动熄灭）。

### 自建 UDP 中继
在任意有公网 IPv4 的服务器上放行 UDP `37373` 端口后运行：

```bash
python3 gbr3_relay.py --host 0.0.0.0 --port 37373 -v
```

### 实机验证与许可
- 已在 **NDSL（Slot-2 Patch）+ 3DS（Save）** 实机通过手机热点 + 公网 UDP 中继验证：无线适配器远程交换、虚拟连线连续 4 次零失败交换及顺滑走动；v1.3 本地面对面模式与单机音频/画面基线完整保留。
- 源码保留全部上游（Gericom / Wokann / BlocksDS DSWifi）原有版权及许可声明。
