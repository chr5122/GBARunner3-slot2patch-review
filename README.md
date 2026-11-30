# GBARunner3 社区改进

在 NDS／NDSL 上从 Slot-2 卡带运行，或通过 TWiLight Menu++ 从 SD 卡启动。这里提供单机改进、本地联机和公网联机原型。

## 下载

| 版本 | 下载与用途 |
| --- | --- |
| **1.3 本地联机** | [Patch](releases/v1.3/GBARunner3_slot2patch1.3.nds?raw=true) · [Save](releases/v1.3/GBARunner3.nds?raw=true) · [配置、源码与使用说明](releases/v1.3/README.md) |
| **1.4 Online 原型 · 测试中** | [发布页与已知问题](https://github.com/chr5122/GBARunner3-slot2patch-review/releases/tag/v1.4-online-prototype) · [Patch／Save 测试包](https://github.com/chr5122/GBARunner3-slot2patch-review/releases/download/v1.4-online-prototype/GBARunner3-v1.4-online-prototype.zip) |
| **1.1 A20 单机** | [Patch](releases/v1.1/patch/GBARunner3_A20_wave_resume.nds?raw=true) · [Save](releases/v1.1/save/SAVE_A20_HBLANK_SR2.nds?raw=true) · [版本说明与校验值](releases/v1.1/README.md) |

**Patch** 从 Slot-2 卡带运行，可加载 SD 卡差分补丁，存档写回卡带。**Save** 从 SD 卡读取完整 ROM，有匹配的 Slot-2 卡带时可用卡带存档，其余情况使用 SD 存档。两台联机时选择同一种模式。配置、键位和支持范围见对应版本说明。

## 工具与开发资料

- [电脑端差分打包工具（macOS／Windows）](docs/TOOLS.md)
- [版本沿革](docs/VERSION_HISTORY.md) · [小更新索引](docs/CHANGE_INDEX.md) · [验证状态](docs/STATUS.md)
- [早期试验和审阅归档](docs/archive/early-review/README.md) · [Wokann 上游 PR](docs/UPSTREAM_PRS.md)

GBARunner3 由 Gericom 及贡献者开发，Slot-2 Patch／Save 基线来自卧看微尘（Wokann）。[署名与许可](NOTICE.md)
