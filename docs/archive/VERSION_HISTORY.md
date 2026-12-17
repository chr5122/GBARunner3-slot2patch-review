# GBARunner3 版本沿革

> 历史记录，保留撰写时的版本与验证状态。最新使用方法见 [v1.5 首页](../../README.md)，各版下载见 [版本列表](../../releases/README.md)。

[首页](../../README.md) · [下载 v1.3](../../releases/v1.3/README.md) · [版本指纹](VERSIONS.md) · [小更新索引](../CHANGE_INDEX.md) · [Wokann 上游 PR](../UPSTREAM_PRS.md)

## 版本编号

| 版本 | 含义 | 入口 |
| --- | --- | --- |
| **1.0 · 上游基线** | 卧看微尘（Wokann）的 Slot-2 Patch／Save 分支。1.0 是本项目沿革采用的编号。 | [Wokann 源码](https://github.com/Wokann/GBARunner3) |
| **1.1 · A20 单机版** | 现有单机版本。A20 是音频改进编号，Save 基线同时包含 H1 和 SR2。 | [Patch A20](../../releases/v1.1/patch/README.md) · [Save A20＋H1＋SR2](../../releases/v1.1/save/README.md) |
| **1.2 · RFU 无线联机** | 在 1.1 单机改进的基础上加入本地无线，后续修复无线启动、退出和存档读取。 | [1.2 历史更新](V1_2_HISTORY.md) |
| **1.3 · 本地双模联机** | RFU 无线与虚拟有线，加入联机热键、写卡防爆音和 RTC 自动回退。 | [1.3 下载与说明](../../releases/v1.3/README.md) |
| **1.4 Online · 测试中** | 公网联机已有 Patch／Save 原型及 UDP 中继。 | [原型下载](https://github.com/chr5122/GBARunner3-slot2patch-review/releases/tag/v1.4-online-prototype) · [测试状态](STATUS.md#14-online-测试中) |

## 小修复如何累积

Patch 与 Save 从 Wokann 的不同分支发展，两套程序各有独立的源码与文件。

| 时间／阶段 | Patch 线 | Save 线 |
| --- | --- | --- |
| 早期单机修复 | D2 自动 PRE／减少运行期写盘 → G1 声音 DMA 回绕 → romopt 无占位文件启动 → R1 读取失败保护 → B3 缓存跳转 | G1S 声音 DMA 回绕 → G1S＋B3 缓存跳转 |
| 1.1 单机版 · 画面、重启与音频 | H1 窗口 DMA、SR2 软重启，后续 A16–A20 优化 Direct Sound 和波形声道 | SR2 等单机修复逐步移植，11 月 21 日的 Save A20＋H1＋SR2 将 A20 音频带入 Save 单机版 |
| 11 月 20–21 日 · v1.2 阶段 | RFU 本地无线，标题页爆音／批量读档，以及无线启动与退出修复 | 同步 RFU、音频和相关修复，SaveIO Guard 加固 SD 存档读取。此阶段的程序为本地归档。 |
| 11 月 22–26 日 · v1.3 阶段 | 在单机和 RFU 基础上加入联机热键、虚拟有线、绿宝石兼容修复、写卡防爆音及 RTC 回退 | 同步联机模式和 RTC，继续提供从 SD 启动完整 ROM 的 Save 版 |

单项材料和上游 PR 各有父本，箭头表示功能演进。具体差异、构建指纹和验证范围分别见 [Patch](../PATCH.md)、[Save](../SAVE.md)、[v1.2 历史更新](V1_2_HISTORY.md) 与 [版本指纹](VERSIONS.md)。

## 1.3 的中间构建与公开版本

| 构建 | 在 v1.3 开发中的位置 |
| --- | --- |
| 11 月 25 日 v1.3 | 早期整合，基于 r15 加入无匹配卡带时的时钟回退。 |
| v1.3.1 | 补齐无 RTC 或电池异常卡带的探测和回退。 |
| v1.3.2 | 补齐日版与美版红／蓝宝石的虚拟有线适配。 |
| v1.3.3 | 补齐美版火红／叶绿的虚拟有线适配。 |
| **11 月 26 日 v1.3** | 汇总上述测试改动，以 v1.3 名称提供 Patch 和 Save。GitHub 下载对应这份构建。 |

技术细节与每阶段的验证记录见 [v1.3 更新日志](../../releases/v1.3/CHANGELOG.md)。早期单项真机反馈和整合构建的回归结果分别对应各自的文件。

## 早期材料整合与固定入口

### 2026 年 11 月初的材料整合

- [#2](https://github.com/chr5122/GBARunner3-slot2patch-review/pull/2)：G1S 音频移植材料已合入。
- [#3](https://github.com/chr5122/GBARunner3-slot2patch-review/pull/3)：patch B3 / save G1S+B3 两套材料已合入。
- [#5](https://github.com/chr5122/GBARunner3-slot2patch-review/pull/5)：新版工具材料和已有 Mac / Windows 包已合入。
- [#4](https://github.com/chr5122/GBARunner3-slot2patch-review/pull/4)：早期重复工具 PR 已关闭，并指向 #5；分支、旧包和讨论保留。

使用 merge commit 保留原功能提交，没有压成一个丢失功能边界的大提交。#2 的根校验清单冲突仅合并双方新增字段，保留 main 既有 romopt 记录和全部 G1S 字段。

### 固定的历史入口

| 内容 | 固定提交／备份 |
|---|---|
| 整合前 main | [`2357c761`](https://github.com/chr5122/GBARunner3-slot2patch-review/tree/2357c761b48148e9d7484b19088631b6a11d225b)；另保留分支 `archive/main-before-consolidation-20261101` |
| G1S 原材料 | [`52cc8992`](https://github.com/chr5122/GBARunner3-slot2patch-review/tree/52cc8992b6d84fe8c30f0bdc2d5db9d5190a8954/g1s_dma_wrap) |
| B3 两模式原材料 | [`ef30682f`](https://github.com/chr5122/GBARunner3-slot2patch-review/tree/ef30682f928dfc59a8edd49dd858faee53a59603) |
| 工具早期 PR #4 | [`cd314492`](https://github.com/chr5122/GBARunner3-slot2patch-review/tree/cd3144928496fd9995e2b6317d50a103b6ef536c/slot2patch_tool_v2) |
| 工具当前 PR #5 | [`53f27641`](https://github.com/chr5122/GBARunner3-slot2patch-review/tree/53f27641a881ab4941cb81b5eca1feda6a48a328/slot2patch_tool_v2) |
| D2 / G1 旧首页 | [历史文稿](../HISTORY_D2_README.md) · [原始字节副本](README_D2_G1.original.txt) |

现有功能分支继续保留，不删除历史记录。无需为了阅读完整材料切分支；作者以后仍可通过这些提交和 PR 单独审核。

上述合并发生在本仓库，记录的是 11 月初的材料整理。


### 2026-11-02 H1＋SR2 合入社区 PATCH 主线

用户确认 SR2 实机验证成功并要求与 H1 一同并入主线。以准确 H1 为父本整合 SR2；首次组合回归发现 H1 分开读取行号／状态的跨行误过滤，补充一致采样后重新通过大小光圈与软重启回归。完整源码 commit `65866604e5fd4e90c51eb32e6ea34bb251d075c4`；不含 A2，不改变 save。上游独立 PR #9 保留供作者审阅，本仓库 main 的整合不等于上游已合并。
