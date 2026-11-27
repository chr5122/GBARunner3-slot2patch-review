# GBARunner3 v1.3：本地联机实验版

基于 Gericom 的 GBARunner3 和卧看微尘（Wokann）的 Patch / Save 分支，增加 GBA 无线适配器模拟、虚拟联机线及单机音频改进。NDSL Patch 与 3DS Save 程序与 iCloud 发布包的 SHA-256 一致。

- `L + R + X`：RFU 无线模式；`L + R + Y`：虚拟有线模式。两台设备需使用同一模式。
- `GBARunner3_slot2patch1.3.nds`：NDS/NDSL 槽 2 卡带 Patch 版。
- `GBARunner3.nds`：Save 版，可用于 TWiLight Menu++。
- `GBARunner3-v1.3-configs.zip`：游戏配置；`GBARunner3-v1.3-source.tar.gz`：Patch 和 Save 两套源码。
- 本目录不提供游戏 ROM、BIOS、存档或汉化补丁；使用自己的文件。原始更新说明见 CHANGELOG.md，校验值见 SHA256SUMS.txt。

## 测试范围

项目记录包含部分 NDSL + 3DS 真机联机和声音测试；三态 RTC、部分游戏版本和跨版本组合还需逐项实机验证。CHANGELOG 中“全覆盖”“零坏档”等为历史记录表述，不能作为所有场景均已验证的保证。请先备份存档，用副本测试。

## 来源与许可

GBARunner3：Gericom；Patch / Save 基线：Wokann；无线初始化部分参考 BlocksDS DSWifi，保留其 MIT 许可及各作者署名。源码中保留原有版权和许可声明。GBARunner2 的无线架构是灵感来源，源码注释称没有复制其代码；项目整体发布许可已向上游询问，尚待确认。

本目录仅对应 1.3 本地联机；1.4 公网原型不包含在内。
