# GBARunner3 (Unofficial Fork) v1.5 — Unified Dual-Core & Smooth Save (2026-12-16)

> Unofficial community fork of GBARunner3 for NDSL (Slot-2 GBA cartridge) and DSi / 3DS (TWiLight Menu++), combining Patch + Save cores into a single `.nds` with smooth audio-safe saving and native DS Wi-Fi local & online multiplayer.

## What's New in v1.5 (vs. v1.4)

- **Single-File Unified Dual-Core `.nds` (`GBARunner3_v1.5.nds`)**:
  - Embeds both the **Patch** and **Save** ARM9 cores with a shared binary-compatible ARM7 binary (zero runtime RAM or performance overhead — only the selected core is copied into VRAM-A at boot).
  - **Pure automatic routing** (no shoulder-button force override):
    - Launched with a `.gba` argument (e.g., TWiLight Menu++ ROM selection) → **Save core** (full-speed SD ROM + automatic matching Slot-2 cart save/RTC or SD `.sav`).
    - Launched directly (`.nds`, no argument) → **Patch core** if a valid GBA cartridge is inserted in Slot-2, otherwise **Save core** (`/rom.gba`).
  - Relocates `argc`/`argv` into `0x02000000..0x020007FF` (GBA EWRAM `.secure`, below `gbarunner9`'s `0x02040000` `.ewram`/`.ewram.bss`) so direct `.gba` launches from TWiLight Menu++ work cleanly.
- **Optional `.patch` Support for Retail Cartridges**:
  - Patch core now cleanly skips missing `.patch` files (`FR_NO_FILE` / `FR_NO_PATH`) and boots unpatched retail Slot-2 cartridges directly, while still failing closed on corrupt/unreadable `.patch` files.
- **Smooth, Glitch-Free Slot-2 Flash Saving (Patch & Save Cores)**:
  - Removed the Plan A audio mute during Flash saves.
  - ARM9 IRQs remain masked only during the 4–6 byte Flash command sequence (`< 3 µs`); nested DS IRQs (`vm_enableNestedIrqs()`) stay enabled during Flash erase polling and byte-program waits so ARM7 DirectSound FIFO refills (`~1.2 ms` period) respond within `< 3 µs` with zero pitch-bend or crackle.
  - Yields periodically to GBA VBlank (`slot2YieldToGbaIrqs` / `swi 0x9F`) and skips unchanged 4 KB sectors via `slot2FlashVerifyBlock`.
- **Smooth, Dropout-Free SD `.sav` Saving (Save Core)**:
  - Restored User-mode IRQ-enabled path (`0x10`) with 512-byte chunked User-Mode SWIs (`0x9B..0x9E`).
  - Added `f_sync_data()` in FatFs to flush dirty sector buffers without rewriting FAT directory entries on pre-allocated `.sav` files (eliminates 30–100 ms random-write audio dropouts).
  - Added a 512-byte EWRAM compare buffer (`sSaveVerifyBuf`) to skip writing unchanged sectors to SD.
- **Preserves All v1.4 Wireless & Online Multiplayer Features**:
  - `L + R + X`: Wireless Adapter (RFU) mode (green border).
  - `L + R + Y`: Virtual Link Cable mode (cyan border).
  - `L + R + Select`: Toggle Local / Online UDP relay (`/_gba/wifi.ini`).

## Quick Start

- **TWiLight Menu++ (3DS / DSi / NDSL flashcart)**: Rename `GBARunner3_v1.5.nds` to `GBARunner3.nds` and place it in `/_nds/TWiLightMenu/emulators/`, then launch any `.gba` ROM directly.
- **NDSL Slot-2 Cartridge (with or without `.patch`)**: Launch `GBARunner3_v1.5.nds` directly from any folder on your flashcart.

## Verification

- **0 cross-mode veneers** (`_from_arm` / `_from_thumb`) across all 3 ELFs (`bootstrap`, `patch` ARM9, `save` ARM9).
- **Real-hardware verified on NDSL**: Patch mode Slot-2 cartridge saving (smooth visuals & clean audio) and Save mode direct `.gba` ROM launch + SD `.sav` saving (clean boot & zero audio dropouts).

---

## v1.5 中文更新摘要

- **Patch + Save 单文件双核合一（`GBARunner3_v1.5.nds`）**：
  - 同一份 `.nds` 自动路由：TWiLight Menu++ 直接点 `.gba` 启动 → 自动进 **Save 内核**（全速跑 SD ROM，插匹配实卡自动读写实卡存档，否则读写 SD `.sav`）；直接点 `.nds` 启动 → 检测到 Slot-2 实卡自动进 **Patch 内核**（有 `.patch` 挂汉化，无 `.patch` 直接玩原版卡），未插卡回退 Save 内核。
  - 启动阶段将 `argc`/`argv` 重定位至 `0x02000000..0x020007FF`，彻底避免合并版体积增大导致 `argv[1]` 被内核清零。
- **Slot-2 实卡丝滑无杂音存档**：取消存档静音；仅发 4–6 字节 Flash 命令时关中断（`< 3 µs`），擦写等待期间开启嵌套 DS 中断确保 DirectSound 音频 FIFO 零断流，同时周期让出 GBA VBlank 并跳过未变更 4 KB 扇区。
- **SD 卡 `.sav` 丝滑无断音存档**：恢复用户态开中断 512 字节分块写入；新增仅落盘脏数据的 `f_sync_data()` 消除每扇区 FAT 目录项随机写卡顿，并跳过未变更 512 字节扇区。
- **完整继承 v1.4 本地与公网联机**：`L+R+X` 无线适配器、`L+R+Y` 虚拟连线、`L+R+Select` 本地/公网切换。
- **校验结果**：全部 3 个 ELF 跨模式 veneer 均为 **0**，NDSL 实机 Patch / Save 双模式启动与存档音画表现均已验证通过。
