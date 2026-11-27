# GBARunner3 社区改进

这个仓库记录了 GBARunner3 的卡带汉化、单机修复和本地联机开发。**v1.3 是把这些改动装进同一套 Patch／Save 程序的社区版本**。D2、G1、B3、H1、SR2、A17、A20 等是开发时使用的小修复或测试编号，原来的提交和测试记录仍可按编号查找。[查看版本沿革](docs/VERSION_HISTORY.md)

## 下载并选择运行方式

| 你想做什么 | 选哪个版本 |
| --- | --- |
| 在 NDS／NDSL 上从 Slot-2 正版卡带运行，实时加载 SD 卡上的差分补丁 | [v1.3 Patch 版](releases/v1.3/GBARunner3_slot2patch1.3.nds?raw=true) |
| 在 3DS／DSi／NDSL 上通过 TWiLight Menu++ 运行 SD 卡上的完整游戏文件 | [v1.3 Save 版](releases/v1.3/GBARunner3.nds?raw=true) |
| 留一份单机对照，或只验证音频、HBlank 和软重启 | [Save A20＋H1＋SR2 单机基线](save_a20/README.md) |
| 在电脑上制作卡带差分补丁 | [电脑工具与下载](docs/TOOLS.md) |

Patch 使用卡带存档。Save 默认使用匹配的 Slot-2 卡带存档，没有匹配卡带时使用 SD 上的存档。联机前双方选择同一种模式。火红、叶绿、绿宝石可用 RFU 或虚拟有线，红、蓝宝石走虚拟有线。配置、键位和实机验证范围见 [v1.3 使用说明](releases/v1.3/README.md)。

## v1.3 是怎么来的

| 阶段 | 主要变化 | 记录 |
| --- | --- | --- |
| 单机修复 | D2／romopt 启动和预缓存，G1／G1S 声音回绕，R1 的 SD 缓存读取保护，B3 缓存跳转 | [Patch 记录](docs/PATCH.md) · [Save 记录](docs/SAVE.md) |
| 单机基线 | H1 修复 HBlank／窗口 DMA 时序，SR2 修复软重启；A16–A20 改进声音，Save 后来同步 A20 | [H1＋SR2](h1_sr2_mainline/README.md) · [A17 对照](audio_a17/README.md) · [A18–A20 对照](audio_a18_a20/README.md) |
| v1.2 联机阶段 | 加入 RFU，无线退出、3DS 启动和 SD 存档读取逐项修复 | [v1.2 历史更新](docs/V1_2_HISTORY.md) |
| v1.3 公开整合 | 游戏内开关联机、虚拟有线扩展到三世代五作、写卡防爆音和 RTC 自动回退 | [v1.3 更新日志](releases/v1.3/CHANGELOG.md) |

11 月 25 日和 26 日各有一份叫 v1.3 的构建。GitHub 提供的是 **11 月 26 日整合版**，它汇总了中间标为 v1.3.1、v1.3.2、v1.3.3 的测试改动。[版本和校验值](docs/VERSIONS.md)

## 查源码、测试和上游审阅

- **查看代码和构建。** [v1.3 双版本源码](releases/v1.3/GBARunner3-v1.3-source.tar.gz?raw=true) · [历史测试状态](docs/STATUS.md) · [版本指纹](docs/VERSIONS.md)
- **逐项审阅小修复。** Wokann 仓库的 PR 分别审阅对应功能，状态见 [上游 PR 索引](docs/UPSTREAM_PRS.md)。本仓库内部哪些材料已经整合，见 [审阅材料](docs/REVIEW.md)。

GBARunner3 源自 Gericom 及项目贡献者，Slot-2 Patch／Save 基线源自卧看微尘（Wokann）。相关署名与许可证见 [NOTICE](NOTICE.md)。
