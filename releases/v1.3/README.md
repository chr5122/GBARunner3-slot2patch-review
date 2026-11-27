# GBARunner3 v1.3 本地联机版

**2026 年 11 月 26 日的社区整合构建。** 它继承 A20 音频、H1 画面时序和 SR2 软重启，也汇总了 v1.2 的 RFU 联机工作及随后 v1.3.1 到 v1.3.3 的 RTC 和游戏适配。老的测试编号和两次 v1.3 构建的关系见 [版本沿革](../../docs/VERSION_HISTORY.md)。

| 下载 | 用途 |
| --- | --- |
| [Patch 版](GBARunner3_slot2patch1.3.nds?raw=true) | NDS／NDSL 从 Slot-2 卡带启动，可配合差分补丁使用。 |
| [Save 版](GBARunner3.nds?raw=true) | 在 TWiLight Menu++ 环境下从 SD 启动完整 ROM。 |
| [配置 ZIP](GBARunner3-v1.3-configs.zip?raw=true) | 解压后将 `_gba/configs/` 合并到 SD 卡。 |
| [Patch／Save 源码](GBARunner3-v1.3-source.tar.gz?raw=true) | 双版本源码快照及版权、许可文件。 |

[SHA-256 校验值](SHA256SUMS.txt) · [完整更新日志](CHANGELOG.md) · [v1.2 历史更新](../../docs/V1_2_HISTORY.md)

## 联机模式与验证范围

| 游戏 | 游戏内模式 |
| --- | --- |
| 火红、叶绿、绿宝石 | `L + R + X` 打开 RFU，无线柜台或联盟大厅。也可用 `L + R + Y` 打开虚拟有线，进入有线柜台。 |
| 红宝石、蓝宝石 | `L + R + Y` 打开虚拟有线，进入有线柜台。 |

两台主机使用同一模式。绿框表示 RFU 开启，青框表示虚拟有线开启，红框表示关闭。启动、文件布局和存档方式参见 [Patch](../../docs/PATCH.md) 与 [Save](../../docs/SAVE.md)。游戏 ROM、BIOS、存档与差分补丁需自行准备。

项目记录覆盖部分 NDSL＋3DS 实机联机、进房走动与写卡防爆音测试。11 月 26 日定版记录了 melonDS 双机 900 帧回归。三态 RTC、部分日美版及跨版本组合仍需逐项实机验证。[各阶段验证记录](CHANGELOG.md)

GBARunner3 来自 Gericom 及项目贡献者，Patch／Save 基线来自卧看微尘（Wokann）。部分 NTR Wi-Fi 初始化参考 BlocksDS DSWifi 的 MIT 实现，相关许可和署名随源码保留。项目整体发布许可的询问仍待回复。[许可讨论](https://github.com/Gericom/GBARunner3/issues/208#issuecomment-7121486039)
