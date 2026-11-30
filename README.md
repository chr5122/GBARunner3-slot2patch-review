# GBARunner3 社区改进

这个项目以卧看微尘（Wokann）的 Slot-2 Patch／Save 分支为基线，逐步加入单机音频与画面修复、RFU 本地无线、虚拟有线，以及通过 UDP 中继的公网联机。**同场联机用 1.3，参与公网联机研究用 1.4 原型，只玩单机可选 1.1 A20。**

## 版本与下载

| 版本 | 这一版增加了什么 | 下载和记录 |
| --- | --- | --- |
| **1.4 Online · 测试中** | 在双模联机基础上加入 Wi-Fi 配置和 UDP 中继，可跨网络测试 RFU 或虚拟有线。 | [发布说明](https://github.com/chr5122/GBARunner3-slot2patch-review/releases/tag/v1.4-online-prototype) · [Patch／Save 测试包](https://github.com/chr5122/GBARunner3-slot2patch-review/releases/download/v1.4-online-prototype/GBARunner3-v1.4-online-prototype.zip) |
| **1.3 · 本地双模整合版** | 保留 RFU，加入虚拟有线和游戏内联机热键，汇总 1.3.1–1.3.3 的 RTC 回退与日美版适配，并处理 Slot-2 写档时的音频爆音。 | [Patch](releases/v1.3/GBARunner3_slot2patch1.3.nds?raw=true) · [Save](releases/v1.3/GBARunner3.nds?raw=true) · [配置与源码](releases/v1.3/README.md) · [完整更新日志](releases/v1.3/CHANGELOG.md) |
| **1.2 · RFU 本地无线** | 首次用掌机 Wi-Fi 模拟 GBA 无线适配器。这个阶段还处理了 3DS 无线初始化、联机退出、标题页爆音、Flash 批量读档和 SaveIO Guard。 | [更新、验证记录与固件校验值](docs/V1_2_HISTORY.md)。1.2 测试包仅本地归档，公开下载从 1.3 整合版开始。 |
| **1.1 · A20 单机版** | 汇总 Direct Sound 和波形声道的音频改进，处理播放中换档及静音恢复，包含 H1 窗口 DMA 和 SR2 高 ROM 软重启修复。 | [Patch A20](releases/v1.1/patch/GBARunner3_A20_wave_resume.nds?raw=true) · [Save A20＋H1＋SR2](releases/v1.1/save/SAVE_A20_HBLANK_SR2.nds?raw=true) · [版本说明与校验值](releases/v1.1/README.md) |
| **1.0 · 上游基线** | 本项目对卧看微尘的 Patch／Save 基线采用的沿革编号。 | [Wokann 源码](https://github.com/Wokann/GBARunner3) · [固定父本和版本指纹](docs/VERSIONS.md) |

想查某个问题在哪次修改，可以按 [D2、G1、B3、H1、SR2、A17–A20 等代号查小更新](docs/CHANGE_INDEX.md)，或查看 [完整版本沿革](docs/VERSION_HISTORY.md)。

## Patch 和 Save 怎么选

| 运行方式 | 游戏从哪里读 | 存档写到哪里 |
| --- | --- | --- |
| **Slot-2 Patch** · NDS／NDSL | 从 Slot-2 GBA 卡带读，可从 SD 加载差分补丁。 | 写回卡带。[Patch 启动与目录说明](docs/PATCH.md) |
| **SD Save** · TWiLight Menu++ | 从 SD 读取完整游戏文件。 | 有游戏代码匹配的 Slot-2 卡带时使用卡带存档，否则使用同名 SD `.sav`。[Save 启动与目录说明](docs/SAVE.md) |

在电脑上给卡带用的汉化内容制作差分包，可用 [macOS／Windows 差分打包工具](docs/TOOLS.md)。

## 联机模式与实机反馈

**1.3 本地联机**使用 `L+R+X` 开启 RFU 无线，去游戏内无线柜台或联盟大厅。火红、叶绿、绿宝石可用无线；想走有线柜台时，按 `L+R+Y` 开启虚拟有线，红宝石和蓝宝石也走这条路径。两台选同一种模式。具体地区版本与验收范围见 [1.3 联机说明](releases/v1.3/README.md)。

**1.4 公网联机原型**需要 2.4 GHz 无密码热点。测试包附 Wi-Fi 配置模板和自建 UDP 中继脚本，两台填写同一个中继地址、端口和房间号。现阶段可能出现进房报错、房内走动卡顿或确认交换后断开。测试时用备份存档，交换完成后重启两边核对读档。[1.4 测试说明](https://github.com/chr5122/GBARunner3-slot2patch-review/releases/tag/v1.4-online-prototype)

欢迎在 [Issues](https://github.com/chr5122/GBARunner3-slot2patch-review/issues) 提交成功和失败的记录。请注明机型、Patch／Save、固件和游戏版本、联机模式、谁当组长，以及双方最后停在哪一步。

## 源码与审阅

- [1.3 Patch／Save 源码、固件和 SHA-256](releases/v1.3/README.md) · [各阶段实机与模拟器验证](docs/STATUS.md)
- [上游 PR 索引](docs/UPSTREAM_PRS.md) · [早期实验、补丁与构建记录](docs/archive/early-review/README.md)

GBARunner3 由 Gericom 及贡献者开发，Slot-2 Patch／Save 基线来自卧看微尘（Wokann）。本地无线驱动部分保留了 BlocksDS DSWifi 的 MIT 许可与作者署名。[来源与许可](NOTICE.md)
