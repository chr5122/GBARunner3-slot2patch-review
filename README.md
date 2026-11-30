# GBARunner3 社区改进（Slot-2 Patch / Save & 联机研究）

本项目基于 [Gericom/GBARunner3](https://github.com/Gericom/GBARunner3) 与 [Wokann/GBARunner3](https://github.com/Wokann/GBARunner3)（`cache-hicode/slot2patch` 与 `cache-hicode/slot2save`），聚焦于 **NDSL / 3DS 上 GBA 正版卡带差分汉化、单机音频/画面/软重启修复，以及宝可梦三世代本地无线与虚拟有线联机**。

当前公开版本为 **v1.3（2026-11-26）**，同时提供 Patch 与 Save 双版本程序及完整源码快照。

## 快速下载（v1.3）

| 你的使用场景 | 下载文件 | 说明 |
| --- | --- | --- |
| **NDS / NDSL** 插 Slot-2 正版卡带，加载 SD 卡差分补丁 | [GBARunner3_slot2patch1.3.nds](releases/v1.3/GBARunner3_slot2patch1.3.nds?raw=true) | 使用卡带本体存档，适合卡带汉化与实卡联机 |
| **3DS / DSi / NDSL** 通过 TWiLight Menu++ 运行 SD 卡完整 ROM | [GBARunner3.nds](releases/v1.3/GBARunner3.nds?raw=true) | 有匹配卡带时默认用卡带存档，否则用 SD 存档 |
| 游戏配置文件 | [GBARunner3-v1.3-configs.zip](releases/v1.3/GBARunner3-v1.3-configs.zip?raw=true) | 解压后将 `_gba/configs/` 合并到 SD 卡根目录 |
| 双版本完整源码快照 | [GBARunner3-v1.3-source.tar.gz](releases/v1.3/GBARunner3-v1.3-source.tar.gz?raw=true) | 含 Patch / Save 完整源码与许可证文件 |
| 电脑端卡带差分补丁工具 | [电脑工具与下载](docs/TOOLS.md) | 用于生成 Slot-2 差分补丁 |

完整更新记录与校验值见 [v1.3 使用说明](releases/v1.3/README.md)、[v1.3 更新日志](releases/v1.3/CHANGELOG.md) 与 [SHA256SUMS.txt](releases/v1.3/SHA256SUMS.txt)。

## 游戏内联机热键（v1.3）

联机前双方开启同一种模式即可，无需手动改配置文件：

| 热键 | 边框颜色 | 模式 | 适用游戏 |
| --- | --- | --- | --- |
| `L + R + X` | 绿框（再按红框关闭） | **RFU 无线适配器** | 火红、叶绿、绿宝石（无线俱乐部 / 联盟大厅） |
| `L + R + Y` | 青框（再按红框关闭） | **虚拟有线（SIOMULTI）** | 红宝石、蓝宝石、绿宝石、火红、叶绿（有线柜台，支持跨版本交换） |

## 给想参与研究的开发者

如果你想阅读实现、复现编译或参与联机研究，建议直接从以下三份文档入手：

- **[架构与核心改动说明（ARCHITECTURE.md）](docs/ARCHITECTURE.md)**：按模块列出 Patch / Save 差异、ARM9↔ARM7 联机数据流、RFU 与虚拟有线挂钩点、A20 音频、HBlank/软重启及三态 RTC 回退的对应源码文件。
- **[编译与调试指南（BUILD.md）](docs/BUILD.md)**：工具链要求、Patch 与 Save 的编译命令、ARM9 纯 ARM 约束检查，以及 `melonDS` 双机联机回归方式。
- **[Wokann 上游 PR 索引（UPSTREAM_PRS.md）](docs/UPSTREAM_PRS.md)**：拆分为独立单项提交给上游审阅的 PR 列表。

### 核心改动速览

| 模块 | 解决的问题 | 关键源码位置 |
| --- | --- | --- |
| **无线联机（RFU）与虚拟有线** | 通过 NDS NTR 本地 Wi-Fi 模拟 GBA 无线适配器（RFU）与有线联机（SIOMULTI），覆盖宝可梦三世代五作 | `arm9/source/Peripherals/Rfu.cpp`、`RfuSwi.s`、`arm7/source/Wireless/RfuRadio.cpp`、`LinkWifi.c` |
| **音频与写卡防爆音（A20）** | 修复 m4a DMA 回绕与波形声道问题；标题页批量读档与同步写卡期间自动平滑静音消除爆音 | `arm7/source/Sound/GbaSound7.c`、`arm9/source/Save/SaveSlot2.cpp`、`SaveFlash.cpp` |
| **画面时序与软重启（H1 / SR2）** | 修复卡带/缓存读取期间的窗口 DMA0 HBlank 时序，以及高位 ROM 下 `A+B+Start+Select` 软重启 | `arm9/source/Peripherals/DmaTransfer.c`、高位 ROM SWI 路径 |
| **三态 RTC 自动回退** | 实卡电池健康走实卡；无卡、无 RTC 芯片或电池耗尽时自动回退 DS/3DS 机身时钟，不触碰 Flash 存档 | `arm9/source/Save/Slot2Rtc.cpp`、`arm7` 时钟共享区 |
| **Slot-2 预缓存与只读保护** | 支持无占位 ROM 启动、自动生成预缓存（PRE）、SD 读失败保护与缓存跳转优化 | `arm9/source/Rom/`、`Save/` |

### 当前开放研究方向

- **跨公网联机（Wi-Fi → 公网 UDP 中继）**：本地 NTR Wi-Fi 联机在 v1.3 已可用；公网中继下的高 RTT / 丢包重传与实机 60 fps 稳定性仍在持续调试中。
- **跨地区与跨版本实机覆盖**：美版火红/叶绿与红/蓝宝石虚拟有线互通、没电正版卡三态 RTC 自动回退等场景欢迎实机反馈。

## 历史记录与署名

早期按阶段记录的开发代号（D2、G1、B3、H1、SR2、A17–A20、v1.2 等）和历史哈希归档在 [docs/archive/](docs/archive/) 中，不影响当前版本使用与阅读。

GBARunner3 源自 Gericom 及项目贡献者，Slot-2 Patch / Save 基线源自卧看微尘（Wokann），部分 NTR Wi-Fi 底层初始化参考 BlocksDS DSWifi（MIT）。详细署名与许可证见 [NOTICE.md](NOTICE.md)。
