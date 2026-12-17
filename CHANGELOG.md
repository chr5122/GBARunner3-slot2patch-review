# GBARunner3 (Unofficial Fork) — v1.5 Release Changelog (2026-12-16)

Built from isolated source tree `work/exp-v1.4.2-unified-20261216/` (locked `v1.3` / `v1.4` archives and `work/exp-routeAB-r7j-20261206/` untouched).

## Release Binary

- `GBARunner3_v1.5_20261216.nds`
  - Size: `398848` bytes
  - SHA-256: `0dab4707279690bd94de4bb368fd405fa2cc361dcc0bad8d27d80b812db77f39`
  - Cross-mode veneers: **0** (`bootstrap`, `patch` ARM9, `save` ARM9)

## Changes Since v1.4 (2026-12-06)

1. **Unified Dual-Core Single `.nds` Bootstrap**
   - Embedded both Patch and Save ARM9 cores with Patch's shared binary-compatible ARM7.
   - Pure automatic routing (no shoulder-button force override): `argc > 1` (`.gba` argument) → Save core; direct `.nds` launch → Patch core when valid Slot-2 GBA cart is present, else Save core (`/rom.gba`).
   - Relocated `argc`/`argv` into `0x02000000..0x020007FF` (GBA EWRAM `.secure` region, below `gbarunner9`'s `0x02040000` `.ewram`/`.ewram.bss`) so TWiLight Menu++ direct `.gba` launches never lose `argv[1]`.
2. **Optional `.patch` Support in Patch Core**
   - Missing `.patch` (`FR_NO_FILE` / `FR_NO_PATH`) cleanly boots unpatched retail Slot-2 cartridges; corrupt/unreadable `.patch` still fails closed.
3. **Smooth Slot-2 Flash Saving (Patch & Save Cores)**
   - Removed Plan A audio mute during Flash saves.
   - Added `slot2YieldToGbaIrqs` (`swi 0x9F`) yielding every ~1 ms during erase polling and every 64 programmed bytes, plus unchanged 4 KB sector skipping (`slot2FlashVerifyBlock`).
   - Enabled `vm_enableNestedIrqs()` during `slot2FlashEraseSector` polling (paired around `slot2YieldToGbaIrqs()`) and `slot2FlashProgramByte` wait loops so `emu_arm7Irq` (`dma_dmaSound`) responds within `< 3 µs`, eliminating DirectSound FIFO starvation pitch-bend/crackle.
4. **Smooth SD `.sav` Saving (Save Core)**
   - Restored User-mode IRQ-enabled path (`0x10`) with 512-byte chunked User-Mode SWIs (`0x9B..0x9E`).
   - Added `f_sync_data()` in FatFs to flush dirty data buffers without rewriting FAT directory entries on pre-allocated `.sav` files, eliminating 30–100 ms random-write audio dropouts.
   - Added 512-byte EWRAM compare buffer (`sSaveVerifyBuf`) in `sav_writeSaveBlockToFile()` to skip unchanged sectors.

---

# GBARunner3 无线联机与单机体验总更新日志（CHANGELOG）

基线：GitHub 公开仓库 [`chr5122/GBARunner3-slot2patch-review`](https://github.com/chr5122/GBARunner3-slot2patch-review) 的 `A20 音频 + H1 画面/窗口 DMA + SR2 软重启` 单机基线。以下所有更新均完整保留 A20 音频与单机基线改动。

## 2026-12-06 — **`v1.4` 正式发布版** / `GBARunner3-v1.4-release-20261206`（公网 UDP 远程联机 + 本地面对面双切，无线适配器与虚拟连线全打通）
- **定版说明**：基于 `RouteAB R7j` 实机定版，在完整保留 v1.3 本地面对面联机与单机基线的基础上，新增 **NDSL / 3DS 原生 Wi-Fi 手机热点直连公网 UDP 远程联机**（零 ESP32、零电脑桥接）：
  - **公网 / 本地热键无缝切换**：`L + R + Select` 切换在线 / 本地模式；`/_gba/wifi.ini` 支持 `online=0` 关闭开机扫网（平时单机不亮粉框），附带零依赖 Python 3 中继服务端 `gbr3_relay.py`。
  - **无线适配器（`L+R+X`）在线加固**：控制帧独立保留槽位、在线发包去重与背压锁存、接收满时暂停不丢帧。
  - **虚拟连线（`L+R+Y`）在线定版优化**：消除重传乒乓风暴；环形缓冲扩容至 32 槽适配实机 12 帧窗口；修复火红/叶绿 `CB2_LinkTrade` 交换动画前 `isMaster` 黑屏死锁；新增 1 帧冗余捎带（`seq` + `seq - 1`，零额外静态内存），单包丢包 16 ms 自动愈合。
  - **发布前审计**：确认 `SLOT2_LOG_ENABLED = 0`（零 SD 卡调试日志写入）、零测试热键、ARM9 0 跨模式跳板（0 veneer）。
- **发布文件**：`GBARunner3_slot2patch1.4.nds`（Patch）与 `GBARunner3_v1.4_save.nds`（Save）。
- **验证状态**：NDSL（Slot-2 Patch）+ 3DS（Save）手机热点跨公网 UDP 中继实机验证通过——无线适配器远程进入联合大厅并交换成功；虚拟连线连续 4 次零失败交换且行走顺滑；本地面对面模式回归无异常。

## 2026-11-26 — **`v1.3` 正式发布版** / `GBARunner3-v1.3-release-20261126`（定版发布：三世代日/美/汉化全作双模联机 + 三态 RTC 自检兜底）
- **定版说明**：将 `v1.3.3` 正式定版为 **`GBARunner 3 v1.3`** 最终发布版，完整汇总 `r15` / `v1.3.1` / `v1.3.2` / `v1.3.3` 全部功能与修复：
  - **三世代日/美/汉化五作全通**：红/蓝宝石（日版 1.0/1.1 含日版底座汉化 + 美版 1.2 含美版底座汉化）虚拟连线；绿宝石与火红/叶绿（日版/汉化 + 美版）RFU 无线（`L+R+X`）与虚拟连线（`L+R+Y`）双模互通。
  - **三态 RTC 自动兜底**：实卡 RTC 健康 -> 走实卡；无卡 / 无 RTC 卡 / 没电实卡 -> 自动切到 DS / 3DS 主机实时时钟，消除干电池警告且不触碰 Flash 存档区。
  - **基线能力全保留**：A20 音频、H1、软重启 `A+B+Start+Select`、Plan A Slot-2 写档静音。
- **内部版号**：NDS 图标标题定版为 **`GBARunner 3 v1.3`**（`GBR3_RFU_v1.3`），发布文件名为 `GBARunner3.nds` 与 `GBARunner3_slot2patch1.3.nds`。
- **验证状态**：`melonDS` 已验证 900 帧补丁版+存档版双机回归通过、原始测试存档哈希未变、双版本 0 跨模式跳板且段预算合规。

## 2026-11-26 — **`v1.3.3`** / `GBARunner3-v1.3.3-frlg-us-cable-20261126`（补齐美版火红 / 叶绿虚拟连线，三世代日美五作全打通）
- **功能**：在 `Rfu.cpp` 的 `kCable` 挂钩表中新增 **美版火红 1.0（`BPRE00`）** 与 **美版叶绿 1.0（`BPGE00`）** 的虚拟连线（`L+R+Y`）及 `GetSioMultiSi` 修复，至此三世代五作（红/蓝/绿宝石/火红/叶绿）的**日版、汉化版、美版**已全部支持 RFU 无线与虚拟连线双模互通：
  - 挂钩点：`DisableSerial=0xb29c`、`LinkMain1=0xb398`、`GetMultiplayerId=0xa404`、`EnableSerial=0xb2f4`、`LinkMain2=0x9aec`（`bl 0xa404` -> `0xf000 0xfc8a`）、`GetSioMultiSi=0xb054`、`gLink=0x03003fb0`、`gWirelessCommType=0x03003f3c`。
  - `Rfu_GetMultiplayerId`：`BPRE` 为 `0x080fa4c8`；`BPGE` 在安装时直接从 `GetMultiplayerId + 0x1c`（`0xa420`）的原生 `BL` 指令动态解码并带指令头校验，确保精确无误。
- **内部版号**：NDS 图标标题更新为 **`GBARunner 3 v1.3.3`**（`GBR3_RFU_v1.3.3`），双版本同步。
- **段体积与纯 ARM**：存档版 `.text=67832 B`、`.itcm=32688 B`、`.ewram=8096/8192 B`、`__bss_end=0x06813800`；补丁版 `.text=60056 B`、`.itcm=32648 B`、`.ewram=28192/28672 B`（余 480 B）、`__bss_end=0x0681ffd0 <= 0x06820000`；两版均 0 跨模式跳板。
- **验证状态**：`melonDS` 已验证：① 美版火红 1.0（`BPRE` rev0）在补丁版与存档版双机启动均正常进入游戏并运行 `LinkMain1`（`gLink@0x03003fb0`）；② 火红 900 帧补丁版+存档版双机回归通过，原始测试存档哈希未变。待实机测试美版火红/叶绿与美版红/蓝宝石 `L+R+Y` 跨版本交换。

## 2026-11-25 — **`v1.3.2`** / `GBARunner3-v1.3.2-rs-jp-cable-20261125`（补齐纯日版 & 美版红蓝宝石虚拟连线挂钩）
- **功能**：将 `Rfu.cpp` 中的红/蓝宝石虚拟连线（`L+R+Y`）扩展为双底座表 `kRs[2]`，同时放行 `AXVJ`/`AXPJ`/`AXVE`/`AXPE`：
  1. **纯日版红/蓝宝石 1.0 & 1.1（含日版 1.1 底座汉化版）**：`DisableSerial=0x5d28`、`LinkMain1=0x5e54`（FNV-1a 签名 `0x754a5df3`）、`GetMultiplayerId=0x5538`、`EnableSerial=0x5d88`、`LinkMain2=0x4d20`（`bl 0x5538` -> `0xf000 0xfc0a`）、`gLink=0x03002fe0`、`u16[8][4]` 矩阵转置。
  2. **美版红/蓝宝石 1.2 原版（`AXVE`/`AXPE`）+ 美版 1.2 底座汉化（`AXVJ`/`AXPJ`）**：保留原挂钩点（`LinkMain1=0x8848`、签名 `0x7a6ef38b`、`gLink=0x03003070`），原版美版 1.2 同步开箱即用。
- **内部版号**：NDS 图标标题更新为 **`GBARunner 3 v1.3.2`**（`GBR3_RFU_v1.3.2`），双版本同步。
- **段体积与纯 ARM**：存档版 `.text=67832 B`、`.itcm=32688 B`、`.ewram=7992/8192 B`、`__bss_end=0x06813800`；补丁版 `.text=60056 B`、`.itcm=32648 B`、`.ewram=28088/28672 B`（余 584 B）、`__bss_end=0x0681ff90 <= 0x06820000`；两版均 0 跨模式跳板。
- **验证状态**：`melonDS` 已验证：① 日版红宝石 1.1（补丁版）+ 日版蓝宝石 1.0（存档版）双机启动均命中 `0x754a5df3` 签名，正常进入游戏并运行 `rs_linkMain1`（`gLink@0x03002fe0 state=1`）无崩溃；② 火红 900 帧补丁版+存档版双机回归通过，原始测试存档哈希未变。待实机用日版红/蓝宝石（原版或日版 1.1 汉化）测试 `L+R+Y` 联机交换。

## 2026-11-25 — **`v1.3.1`** / `GBARunner3-v1.3.1-rtc-health-20261125`（没电卡带 / 无 RTC 卡带自动探测回退机身时间）
- **功能**：在 `v1.3` 无卡带自动回退机身 RTC 的基础上，补全 `Slot2Rtc.cpp` 的 `slot2RtcCheckCartHealth()` 硬件探测，实现**三态自动识别**：
  1. **无匹配卡带**（如 3DS 纯 SD / NDSL 空槽）：直接走 DS/3DS 机身时钟驱动的虚拟 S-3511A RTC。
  2. **插着匹配卡带但电池耗尽或无 RTC 芯片**（老正版卡 CR1616 没电、复刻卡/烧录卡未焊芯片）：首次访问 RTC 时自动探测 `0x080000C8` GPIO 可读性、S-3511A 状态寄存器 `0x63`（`POWER` 位 `0x80` 或保留位异常）及日期 `0x65`（月/日 BCD 合法性）；任一项异常即自动切换至机身硬件 RTC，**完全不触碰 `0x0E000000` 卡带 Flash 存档区**，老卡免焊电池即可恢复树果与时间事件。
  3. **插着电池健康的正版卡带**：探测通过后继续直通实体卡带硬件 RTC，零额外开销。
- **内部版号**：NDS 图标标题更新为 **`GBARunner 3 v1.3.1`**（`GBR3_RFU_v1.3.1`），双版本同步。
- **段体积与纯 ARM**：存档版 `.text=67832 B`、`.itcm=32688 B`、`.ewram=7928/8192 B`、`__bss_end=0x06813800`；补丁版 `.text=60056 B`、`.itcm=32648 B`、`.ewram=28032/28672 B`（余 640 B）、`__bss_end=0x0681ff68 <= 0x06820000`；两版均 0 跨模式跳板。
- **验证状态**：`melonDS` 已验证：① 插着无 RTC 芯片的绿宝石卡带（`BPEE01`）时，补丁版与存档版均自动探测并回退机身 RTC，直入游戏无“内部电池耗尽”提示；② 火红 900 帧补丁版+存档版双机回归通过，原始测试存档哈希未变。待实机用没电老卡与有电正版卡分别验证回退与直通。

## 2026-11-25 — **`v1.3` 正式发布版** / `GBARunner3-v1.3-release-20261125`
基于实机验证通过的 `r15` 定版为 **v1.3 正式发布版**，NDS 图标标题统一为 **`GBARunner 3 v1.3`**（`GBR3_RFU_v1.3`），包含双版本：
- **`GBARunner3.nds`**（存档版 / Save Edition，适用 3DS / DSi / TWiLight Menu++ 及 NDSL）
- **`GBARunner3_slot2patch1.3.nds`**（补丁版 / Slot-2 Patch Edition，适用 NDSL 插实体 GBA 卡带）

### v1.3 完整特性汇总
1. **完整保留单机优化基线**：`A20` 音频优化 + `H1` 画面/窗口 DMA 修复 + `SR2` 游戏内软重启（`A+B+Start+Select`）+ 标题页读档批量加速与防爆音斜坡。
2. **三世代五作双模无线联机（免配置热键）**：
   - **`L+R+X`**（绿框开 / 红框关）：**RFU 无线模式**（支持火红 / 叶绿 / 绿宝石）。
   - **`L+R+Y`**（青框开 / 红框关）：**虚拟连线模式**（支持红宝石 / 蓝宝石 / 绿宝石 / 火红 / 叶绿全五作及跨版本交换，含 `GetSioMultiSi` 修复与单帧零气泡 60 FPS 流水线）。
3. **Slot-2 存卡带干净静音（方案 A）与写入提速**：同步写卡边界自动平滑静音消除卡音/爆音，并跳过已擦除扇区的 `0xFF` 填充字节写入。
4. **双模式 RTC 自动切换**：插匹配实体 GBA 卡带时直通读取卡带硬件 RTC；无匹配卡带时（如 3DS 纯 SD 运行或 NDSL 空槽）自动回退到由 DS/3DS 机身硬件时钟驱动的虚拟 S-3511A RTC，树果/潮汐/时钟事件正常运行。
5. **100% 纯 ARM9 编译**：存档版与补丁版均 0 个跨模式跳板（兼容 NDSL `L4=1` 实机），段体积均留有安全余量（存档版 `.text=66960 B` / `.ewram=7928 B` / `__bss_end=0x06813000`；补丁版 `.text=60056 B` / `.ewram=27160 B` / `__bss_end=0x0681ff68`）。

## 2026-11-24 — `r15` / `rfu-r15-rtc-fallback-20261124`（无卡带自动回退机身硬件 RTC）
- **功能**：有匹配的 Slot-2 GBA 卡带插入时（Save 版 `g_useSlot2Save == true`、Patch 版 `gSlot2Active == true`），保持原卡带硬件 RTC 直通读取不变；无匹配卡带时（如 3DS / TWiLight Menu++ 纯 SD 运行，或 NDSL Slot-2 空槽），自动切换为由 DS/3DS 机身硬件时钟驱动的虚拟 S-3511A RTC，使宝可梦红/蓝/绿宝石的树果、潮汐、电视与时间事件正常工作，不再弹出“内部电池耗尽”提示。
- **实现**：
  1. **ARM7→ARM9 通用共享时钟通道**：在所有游戏通用的 `gbas_shared_t`（`gGbaSoundShared`）末尾追加独立 32 字节对齐缓存行 `hostRtcDateTime[8]`（不动既有 `+0/+4/+44` 音频偏移），ARM9 在 `gbas_init()` 握手前刷出缓存行。ARM7 使用 `libnds7` 的 `rtcTransaction(0x65)` 在启动时读取并缓存 7 字节原始 BCD 机身时间，在 `GBA_SOUND_IPC_CMD_SETUP` 握手时立即写入共享区，此后在主循环每 60 帧（约 1 Hz）刷新一次。
  2. **ARM9 虚拟 S-3511A 状态机**：在 `Slot2Rtc.cpp` 实现完整 3 线串行协议（`0x60` 复位、`0x62/0x63` 状态寄存器恒为 24 小时制且 `POWER=0`、`0x64/0x65` 日期时间、`0x66/0x67` 时间，并自动转换 DS bit6→GBA bit7 上下午标记），同时校验月/日合法性并镜像到 `0x080000C4–C8` 锁定 ROM 缓存块。Save 版将 `Slot2Rtc` 放默认 `.text`（避开 `.ewram` 8 KB 对齐边界），Patch 版放 `.ewram`（避开 `vrama` 尾段紧张区）。
- **内部版号**：NDS 图标标题更新为 `GBARunner 3 r15`（`GBR3_RFU_r15`，存档版与补丁版同步）。
- **段体积与纯 ARM**：存档版 `.text=66960 B`、`.itcm=32688 B`、`.ewram=7928/8192 B`、`__bss_end=0x06813000`；补丁版 `.text=60056 B`、`.itcm=32648 B`、`.ewram=27160/28672 B`、`__bss_end=0x0681ff68 <= 0x06820000`；两版均 0 跨模式跳板。
- **验证状态**：`melonDS` 已验证：① 无卡带存档版绿宝石（`BPEE01`）共享区每秒实时递增（`sec: 13 -> 19 -> 20` BCD），启动直入存档/游戏画面且无电池耗尽弹窗；② 火红 900 帧补丁+存档双机回归无异常，原始测试存档哈希未变。待 3DS（无卡带）与 NDSL（插卡带直通）实机确认时间同步与插卡回切。

## 2026-11-24 — `r14` / `rfu-r14-cable-60fps-20261124`（有线模式人物走动 60 FPS 流水线优化）
- **根因**：此前 `rs_linkMain1()` 完成一轮数据交换并自增 `roundSeq` 后，没有立刻发送下一轮数据，而是空等整整一帧到下次 `LinkMain1` 才发包，且发完当帧立刻返回 `receivedNothing = 1` 阻塞游戏画面，导致有线模式下即使零丢包也最多只能跑 30 FPS（实机偶发抖动时掉到 15–20 FPS），表现为在联机房间内走动明显卡顿（交换动画本身在本地播放所以不卡）。
- **修复**：
  1. **单帧零气泡流水线预发**：抽取 `rs_latchAndSend()`，在每轮 `rs.peerReady` 交付完毕、`++rs.roundSeq` 之后**立即预发下一轮数据包**，让 2–4 ms 的 Wi-Fi 往返与 GBA 16.7 ms 画面渲染并行进行，下一帧进入 `LinkMain1` 时对端数据已就绪，实现接近 60 FPS 丝滑走动。
  2. **丢包重传提速**：将 `rs_vblank()` 中的重传等待从 3 帧（50 ms）缩短为 2 帧（33 ms），偶发丢包恢复更快。
- **内部版号**：NDS 图标标题更新为 `GBARunner 3 r14`（补丁版与存档版同步）。
- **段体积与纯 ARM**：补丁版 `.text=60040 B`、`.itcm=32648 B`、`.ewram=25728/28672 B`（余 2944 B）、`.bss` 末地址 `0x0681ff54`；存档版 `.text=65264/65536 B`、`.itcm=32688 B`、`.ewram=8184 B`；两版均 0 跨模式跳板。
- **验证状态**：`melonDS` 火红 900 帧补丁+存档双机回归完成，原始测试存档哈希未变；**2026-11-24 已在 NDSL（补丁版）+ 3DS（存档版）实机验证通过**——绿宝石正常进游戏无黑屏、有线模式可顺利联机交换且人物走动流畅很多，方案 A 存卡带已消除爆音（保留少量物理 Flash 写入停顿）。

## 2026-11-24 — `r13` / `rfu-r13-emerald-si-fix-20261124`（修复绿宝石与火红/叶绿有线柜台瞬间弹连接错误）
- **根因**：GBARunner3 的 `Peripherals/Sio.s` 在写入 `REG_SIOCNT` 时硬编码置位 `bit 2 (SI = 1)`；绿宝石（`BPEJ` `0xadc4` / `BPEE` `0xb2e8`）与火红/叶绿（`BPRJ` / `BPGJ` `0xaa54`）的 `cable_club.c` 在进有线柜台后会立即调用 `GetSioMultiSi()` 检查 `SI == 1`，一旦为 1 直接设置 `gSpecialVar_Result = 6 (CONNECTION_ERROR)` 弹出“对不起，连接发生错误……请重启之后再试。”（红/蓝宝石没有此检查）。
- **修复**：在 `Rfu.cpp` 的 `CableCfg` 中为全部 4 个版本加入 `GetSioMultiSi` 补丁点（带 `0x4802` 函数头校验），补丁为 `movs r0, #0; bx lr`（`0x47702000u`），不影响 RFU 无线模式（`L+R+X`）和 `Sio.s`。
- **内部版号**：自 `r13` 起，`.nds` 图标标题写入 `GBARunner 3 r13`（NDSL 烧录卡 / 3DS TWiLight Menu++ 菜单可直接看到版号），同时在 `CHANGELOG.md` 和交付目录名中递增记录。
- **段体积与纯 ARM**：补丁版 `.text=60040 B`、`.itcm=32648 B`、`.ewram=25704/28672 B`（余 2968 B）、`.bss` 末地址 `0x0681ff54`；存档版 `.text=65248/65536 B`、`.itcm=32688 B`、`.ewram=8184 B`；两版均 0 跨模式跳板。
- **验证状态**：`melonDS` 火红 900 帧补丁+存档双机回归无异常（原始测试存档哈希未变）；待 NDSL（补丁版绿宝石）+ 3DS（存档版蓝宝石/绿宝石/火红/叶绿）实机验证 `L+R+Y` 有线联机。

## 2026-11-24 — `rfu-slot2-save-audio-20261124`（方案 A：存卡带干净静音 + 写卡跳过 `0xFF`）
- **存卡带防爆音/卡音（方案 A）**：在补丁版与存档版的 `SaveSlot2.cpp` / `SaveFlash.cpp` 同步写卡边界（`programFlashSector`、`slot2FlashEraseSector`、`slot2FlashEraseChip`、`slot2EepromWrite8Bytes`、`sav_syncSlot2Save`）加入可重入静音保护 `slot2AudioMuteBegin/End()`，通过 `gGbaSoundShared.masterEnable` + Cache Flush 触发 ARM7 `GbaSound7.c` 现成的 256 采样（~7.8 ms）平滑斜坡，消除阻塞写卡期间的 FIFO 饥饿卡音与恢复爆音（零修改 ARM7 A20 音频代码，100% 同步落盘零坏档风险）。
- **Flash 写入提速**：`slot2FlashProgramByte()` 增加 `if (data == 0xFF && *ptr == 0xFF) return 0;`，跳过已擦除扇区中大量 `0xFF` 填充字节的冗余编程。
- **清理冗余日志缓冲**：将 `SaveSlot2.cpp` 中未启用的 `sSlot2Log*` 静态变量收进 `#if SLOT2_LOG_ENABLED`。
- **段体积与纯 ARM**：补丁版 `.text=60040 B`、`.itcm=32648 B`、`.ewram=25672/28672 B`（余 3000 B）、`.bss` 末地址 `0x0681ff44`；存档版 `.text=65248/65536 B`、`.itcm=32688 B`、`.ewram=8152 B`；两版均 0 跨模式跳板。
- **验证状态**：`melonDS` 火红 900 帧补丁+存档双机回归无异常（原始测试存档哈希未变）；待 NDSL + 3DS 实机验证存卡带听感与联机。

## 2026-11-24 — `rfu-frlg-cable-20261124`（补丁版瘦身 + 火红/叶绿虚拟连线）
- **补丁版瘦身**：移除 `PerfScreen.cpp` 未启用的画屏/字库/采样统计和 `Slot2Diag.cpp` 未启用的日志刷盘代码（保留 `d2BootWrites*` 启动写保护与 `x1Stop`），补丁版 `.ewram` 净释放 3.3 KB。
- **火红/叶绿虚拟连线（`L+R+Y`）**：逐字节核对日版及汉化 2.6（`BPRJ00`/`BPGJ00`）的 `link.c` 挂钩点（`DisableSerial=0xac7c`、`LinkMain1=0xad78`、`GetMultiplayerId=0x9e24`、`EnableSerial=0xacd4`、`LinkMain2=0x9510`、`gLink=0x03003ff0`、`gWirelessCommType=0x03003f7c`、`Rfu_GetMultiplayerId`: `BPRJ=0x080fb534` / `BPGJ=0x080fb50c`），与 RFU 无线模式共存，实现三世代日/汉化五作全打通。
- **验证状态**：`melonDS` 火红 900 帧回归与 `BPRJ`+`BPGJ` 双机启动无异常；待实机验证。

## 2026-11-24 — `rfu-emerald-cable-fix-20261124`（NDSL 补丁版绿宝石实机黑屏修复）
- **根因**：`crt0.s` 开启 `CP15.c1 = 0x0005D07D`（`bit 15 L4 = 1`），NDSL 实机 ARM946E-S 执行 `ldr pc` 跳板与 `pop {pc}` 时忽略 bit 0 不切换 ARM/Thumb（`melonDS` 未模拟 `L4=1`），导致上一版补丁版中 7 个 Thumb 函数一调用即崩。
- **修复**：移除全部 `[[gnu::target("thumb")]]`，确立补丁版与存档版 100% 纯 ARM（0 个 `_from_arm`/`_from_thumb` 跳板）铁律，恢复 16 槽 `txQueue`，并为挂钩点加上函数头安全校验。

## 2026-11-23 — `rfu-emerald-cable-20261123`（绿宝石双模共存）
- 为绿宝石日/汉化版（`BPEJ00`）与美版（`BPEE00`）加入虚拟连线（`L+R+Y`，青框，`u16[4][8]` 布局），通过 `gWirelessCommType == 1` 自动分流至 `Rfu_GetMultiplayerId`，与 RFU 无线模式（`L+R+X`，绿框）共存，支持绿宝石 ↔ 红/蓝宝石跨版本交换（`melonDS` 握手与房间选择交换验证通过）。

## 2026-11-23 — `rfu-rs-fix-20261123`（红/蓝宝石虚拟连线修复）
- 修正红/蓝宝石（`AXVJ`/`AXPJ`，美版 1.2 底座）`gRecvCmds` 矩阵转置布局（`u16[8][4]`）并恢复 16 槽发送队列。
- **验证状态**：**已在 3DS（存档版）+ NDSL（补丁版）实机联机成功**。

## 2026-11-23 — `rfu-hotkey-20261123`（游戏内免配置热键）
- 新增 `L+R+X`（RFU 无线，绿框）与 `L+R+Y`（虚拟连线，青框）及关闭（红框）边框提示，无需手动在 JSON 里配置 `enableRfu`。

## 2026-11-22 — `rfu-emerald-20261122`（绿宝石 > 2 MB High-ROM RFU 挂钩修复）
- 修复 `RfuSwi.s` 与 `Rfu.cpp` 对绿宝石高位 ROM（`>= 0x08200000`）`librfu` 回调地址与 MPU Region 4 的处理，打通绿宝石 RFU 无线俱乐部。

## 2026-11-21 — `rfu-release-20261121-wififix` & `rfu-saveio-guard-20261121`
- 恢复 `rfu_install()` 后 ARM7 Wi-Fi 就绪静默等待，防止 3DS TWL→NTR Wi-Fi 切换被高优先级音频线程抢占。
- 为 SD 存档批量读取加入定位与长度校验（`saveio-guard`），防止异常短读破坏后续校验。

## 2026-11-20 — `rfu-popfix-20261120` & `rfu-flashfast-20261120`（标题页爆音与切页读档卡顿修复）
- **`rfu-popfix-20261120`**：修复 ARM7 `GbaSound7.c` 在 FIFO A/B 复位与 `masterEnable` 切换时未清零残留采样的问题，并加入 256 采样平滑防爆音斜坡。
- **`rfu-flashfast-20261120`**：优化标题页进入读档菜单时连续读取 ~115 KB Flash 存档的路径，由逐字节 SWI 读取改为块级批量读取（`slot2FlashReadBlock` / `sav_readSaveBlockFromFile`），消除火红/叶绿标题页喷火龙/妙蛙花叫声结束、页面切换时的卡顿与欠载爆音（2026-11-24 实机反馈爆音已消除）。
- 同期完成 `rfu-nullreply`、`rfu-cleanexit`、`rfu-fastpoll` 等 RFU 协议稳定化与 60 FPS 联机交换/对战验证。
