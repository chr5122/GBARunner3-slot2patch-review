# 架构与核心改动说明

[首页](../README.md) · [编译](BUILD.md) · [联机](ONLINE.md)

## v1.5 的启动与存档

[统一启动器](../patch/code/bootstrap/arm9/source/main.cpp) 在启动时只装入一个 ARM9 内核。非空游戏路径优先选择 Save。直接运行时检测 Slot-2，有有效卡带就选择 Patch，其他情况由 Save 打开 `/rom.gba`。两个内核共用 Patch 工程构建的 ARM7。

| 路径 | 在哪里看 |
| --- | --- |
| 卡带与可选汉化 | [Patch 入口](../patch/code/core/arm9/source/main.cpp) · [补丁和预处理缓存](../patch/code/core/arm9/source/Patches/ExternalPatch.cpp) |
| SD 游戏及匹配卡带检测 | [Save 入口](../save/code/core/arm9/source/main.cpp) · [游戏设置](../save/code/core/arm9/source/Application/Settings/GameSettings.h) |
| 卡带 Flash | [Patch 的 SaveSlot2.cpp](../patch/code/core/arm9/source/Save/SaveSlot2.cpp) · [Save 的 SaveSlot2.cpp](../save/code/core/arm9/source/Save/SaveSlot2.cpp) |
| SD 存档 | [分块写入](../save/code/core/arm9/source/Save/Save.cpp) · [FatFs 数据同步](../save/code/core/arm9/source/Fat/ff.c) |
| 本地与公网 | [ARM9 协议](../patch/code/core/arm9/source/Peripherals/Rfu.cpp) · [ARM7 无线驱动](../patch/code/core/arm7/source/Wireless/) · [UDP 中继](../relay/gbr3_relay.py) |

v1.5 的卡带保存会跳过未变化的 4 KiB 扇区，并在 Flash 等待期间响应音频中断。SD 路径按 512 字节比较和写入。具体改动和实机验证范围见 [v1.5 发布说明](../RELEASE_NOTES.md)。

---

## v1.3 历史架构

本文面向希望阅读源码、排查问题或参与二次开发的贡献者，按功能模块说明 **v1.3（Patch / Save 双版本）** 的核心实现位置与硬件约束。

## 1. 两套构建的定位与差异

本仓库的 v1.3 源码快照（`releases/v1.3/GBARunner3-v1.3-source.tar.gz`）包含两棵并行的构建树：

| 构建树 | 上游父本 | 运行目标 | 存储与存档策略 |
| --- | --- | --- | --- |
| **Patch 版** | `Wokann/GBARunner3` `cache-hicode/slot2patch` | NDS / NDSL（插 Slot-2 正版卡带） | 运行时读取实体卡带 ROM + SD 卡差分补丁，读写卡带本体存档 |
| **Save 版** | `Wokann/GBARunner3` `cache-hicode/slot2save` | 3DS / DSi（TWiLight Menu++）及 NDSL | 从 SD 卡运行完整 `.gba` ROM；有匹配卡带优先用卡带存档，否则读写 SD 存档 |

两套构建共享相同的联机协议层、音频修复（A20）、三态 RTC 回退与游戏内热键逻辑，仅在卡带加载、段布局与存档后端上存在差异。

## 2. 联机子系统架构（RFU 无线 & 虚拟有线）

联机功能横跨 **ARM9（GBA 模拟侧）** 与 **ARM7（NTR 无线硬件侧）**，通过主内存中的共享队列 `Mailbox`（`RfuMailbox.h`）与 IPC FIFO 通信：

```text
GBA 游戏 (librfu / cable_club)
        │  ROM 函数挂钩 & SWI 拦截
        ▼
ARM9: core/arm9/source/Peripherals/Rfu.cpp + RfuSwi.s
        │  共享内存环形队列 (in / out) + IPC IRQ
        ▼
ARM7: core/arm7/source/Wireless/RfuRadio.cpp
        │  帧封装 (Wire: magic + seq + Message) 与去重/重发
        ▼
ARM7: core/arm7/source/Wireless/LinkWifi.c
        │  NDS NTR Wi-Fi 硬件寄存器直接收发（参考 BlocksDS DSWifi）
        ▼
2.4 GHz 本地无线（Channel 11）
```

### 2.1 两种联机模式的区别

- **RFU 无线模式（`L + R + X`）**：
  - 模拟 GBA 无线适配器（`librfu` / `STWI`），通过 `Rfu.cpp` 与 `RfuSwi.s` 拦截并响应游戏侧命令，支持火红、叶绿、绿宝石的无线俱乐部与联盟大厅。
  - 针对绿宝石高位 ROM（`>= 0x08200000`）处理了 `librfu` 回调地址与 MPU Region 4 映射。
- **虚拟有线模式（`L + R + Y`）**：
  - 针对宝可梦三世代五作（红/蓝/绿宝石、火红/叶绿的日版/汉化/美版底座），在 `Rfu.cpp` 的挂钩表中对 `LinkMain1`、`LinkMain2`、`EnableSerial`、`DisableSerial`、`GetMultiplayerId` 以及 `GetSioMultiSi` 打运行期补丁。
  - 绕过底层硬件逐字串行时钟同步，改为按轮次（`roundSeq`）通过无线帧交换一帧命令矩阵，并在每轮交付后立即预发下一轮数据，实现接近 60 fps 的房间走动体验。
  - 在绿宝石 / 火红 / 叶绿上与 RFU 共存：当 `gWirelessCommType == 1` 时自动分流回 `Rfu_GetMultiplayerId`。

### 2.2 NTR 无线底层（`LinkWifi.c`）

- 位于 `core/arm7/source/Wireless/LinkWifi.c`（寄存器定义在 `LinkWifiRegs.h` / `LinkWifiFlash.h`）。
- 在 3DS / DSi（TWL 模式）下会先切换回 NTR Wi-Fi 模式，并在初始化期间等待 ARM7 无线就绪，避免被高优先级音频线程抢占导致双机互相搜不到。

## 3. 音频、画面时序、软重启与 RTC

| 模块 | 关键文件 | 实现要点 |
| --- | --- | --- |
| **音频与写卡防爆音** | `core/arm7/source/Sound/GbaSound7.c`<br>`core/arm9/source/Save/SaveSlot2.cpp`<br>`core/arm9/source/Save/SaveFlash.cpp` | 修复 m4a Direct Sound DMA 回绕与波形声道恢复；FIFO 复位与同步写卡边界通过 `masterEnable` 触发 256 采样平滑静音斜坡，消除爆音；Flash 写入跳过 `0xFF` 填充字节；标题页读档改为块级批量读取 |
| **窗口 DMA / HBlank 时序** | `core/arm9/source/Peripherals/DmaTransfer.c` | 在卡带/缓存临界区维护已审计的窗口 DMA0 配置，并用一致采样读取 `DISPSTAT/VCOUNT` 避免跨行误过滤 |
| **高位 ROM 软重启** | ARM9 SWI 分发路径 | 修正高位 ROM 下 SWI 半字选择，使 `A + B + Start + Select` 正确回到 BIOS SoftReset 与开场 |
| **三态 RTC 自动回退** | `core/arm9/source/Save/Slot2Rtc.cpp`<br>ARM7 共享时钟通道 | 自动识别实卡 RTC 状态：电池健康直通实卡；无卡、无 RTC 芯片或状态/日期寄存器异常时自动切换为 DS/3DS 机身硬件时钟驱动的虚拟 S-3511A，不触碰 Flash 存档区 |

## 4. 修改源码时必须遵守的硬件约束

1. **ARM9 必须保持 100% 纯 ARM（零 Thumb 跳板）**：
   - 启动代码 `crt0.s` 将 `CP15.c1` 配置为 `L4 = 1`。NDSL 实机 ARM946E-S 在 `L4 = 1` 下执行 `ldr pc` / `pop {pc}` 不会按 bit 0 切换 ARM/Thumb（而 `melonDS` 未模拟该差异）。
   - 因此 **ARM9 代码禁止混用 Thumb 函数**，链接后必须确认 `_from_arm` / `_from_thumb` 跳板数为 `0`。
2. **ARM9 段体积预算极紧**：
   - Patch 版 `.ewram`（28 KB 上限）与 `.bss` 末地址（`<= 0x06820000`）、Save 版 `.text`（64 KB）与 `.ewram`（8 KB）余量都只有数百字节，新增代码需随时检查 `arm-none-eabi-size` 与链接地址。
3. **ARM7 栈与 WRAM 约束**：
   - ARM7 为 ARMv4T（ARM7TDMI），可在非热点模块使用标准 Thumb-1（`#pragma GCC target("thumb")`）压缩 `.text`；需确保 `__bss_end__` 与 `__sp_usr`（`0x0380fd00`）之间保留充足栈余量。
4. **不要用模拟器行为替代实机硬件假设**：
   - NDSL / 3DS 实机的 NTR Wi-Fi 寄存器状态位（如 `W_TXBUF_LOC3`）、`L4=1` 以及真实卡带写盘时序均与 `melonDS` 存在差异，底层硬件改动务必上实机验证。
