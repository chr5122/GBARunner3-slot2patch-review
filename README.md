# GBARunner3 社区改进

这个仓库记录了 GBARunner3 的卡带汉化、单机修复和本地联机开发。**当前整合下载是 1.3 本地双模联机版，现有单机版统一记作 1.1。** D2、G1、B3、H1、SR2、A17、A20 等开发编号仍可用于查找原提交和测试记录。[查看版本沿革](docs/VERSION_HISTORY.md) · [按版本查小更新](docs/CHANGE_INDEX.md)

## 下载并选择运行方式

| 你想做什么 | 选哪个版本 |
| --- | --- |
| 在 NDS／NDSL 上从 Slot-2 正版卡带运行，实时加载 SD 卡上的差分补丁 | [v1.3 Patch 版](releases/v1.3/GBARunner3_slot2patch1.3.nds?raw=true) |
| 在 3DS／DSi／NDSL 上通过 TWiLight Menu++ 运行 SD 卡上的完整游戏文件 | [v1.3 Save 版](releases/v1.3/GBARunner3.nds?raw=true) |
| 使用 1.1 A20 单机版 | [Patch A20](audio_a18_a20/README.md) · [Save A20＋H1＋SR2](save_a20/README.md) |
| 在电脑上制作卡带差分补丁 | [电脑工具与下载](docs/TOOLS.md) |

Patch 使用卡带存档。Save 默认使用匹配的 Slot-2 卡带存档，没有匹配卡带时使用 SD 上的存档。联机前双方选择同一种模式。火红、叶绿、绿宝石可用 RFU 或虚拟有线，红、蓝宝石走虚拟有线。配置、键位和实机验证范围见 [v1.3 使用说明](releases/v1.3/README.md)。

## 版本路线

| 版本 | 含义 | 入口 |
| --- | --- | --- |
| **1.0 · 上游基线** | 卧看微尘（Wokann）的 Slot-2 Patch／Save 分支。1.0 是本项目沿革采用的编号。 | [Wokann 源码](https://github.com/Wokann/GBARunner3) |
| **1.1 · A20 单机版** | 现有单机版本。A20 是音频改进编号，Save 基线同时包含 H1 和 SR2。 | [Patch A20](audio_a18_a20/README.md) · [Save A20＋H1＋SR2](save_a20/README.md) |
| **1.2 · RFU 无线联机** | 在 1.1 单机改进的基础上加入本地无线，后续修复无线启动、退出和存档读取。 | [1.2 历史更新](docs/V1_2_HISTORY.md) |
| **1.3 · 本地双模联机** | RFU 无线与虚拟有线，加入联机热键、写卡防爆音和 RTC 自动回退。 | [1.3 下载与说明](releases/v1.3/README.md) |
| **1.4 Online · 测试中** | 公网联机已有 Patch／Save 原型及 UDP 中继。 | [测试状态](docs/STATUS.md#14-online-测试中) |

11 月 25 日和 26 日各有一份叫 v1.3 的构建。GitHub 提供的是 **11 月 26 日整合版**，它汇总了中间标为 v1.3.1、v1.3.2、v1.3.3 的测试改动。[版本和校验值](docs/VERSIONS.md)

## 查源码、测试和上游审阅

- **查看代码和构建。** [v1.3 双版本源码](releases/v1.3/GBARunner3-v1.3-source.tar.gz?raw=true) · [历史测试状态](docs/STATUS.md) · [版本指纹](docs/VERSIONS.md)
- **逐项审阅小修复。** Wokann 仓库的 PR 分别审阅对应功能，状态见 [上游 PR 索引](docs/UPSTREAM_PRS.md)。本仓库内部哪些材料已经整合，见 [审阅材料](docs/REVIEW.md)。

GBARunner3 源自 Gericom 及项目贡献者，Slot-2 Patch／Save 基线源自卧看微尘（Wokann）。相关署名与许可证见 [NOTICE](NOTICE.md)。
