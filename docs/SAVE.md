# save 项目：slot2save

> 历史记录，保留撰写时的版本与验证状态。最新使用方法见 [v1.5 首页](../README.md)，各版下载见 [版本列表](../releases/README.md)。

[返回首页](../README.md) · [patch 项目](PATCH.md) · [验证状态](archive/STATUS.md) · [版本哈希](archive/VERSIONS.md)

## 运行方式与父本

SAVE 从 SD 卡读取完整游戏 ROM。当前单机基线默认使用游戏代码匹配的 Slot-2 卡带存档，缺少匹配卡带时使用 ROM 同名的 SD `.sav`。

固定上游为 Wokann 的 `cache-hicode/slot2save`，提交 `1f9b601395c96b0b62a7e0cffd9b7711ce6283bc`。基础 GBARunner3 来自 Gericom 和原项目贡献者。

## 1.1 单机版

**[下载 SAVE_A20_HBLANK_SR2.nds](../releases/v1.1/save/SAVE_A20_HBLANK_SR2.nds?raw=true)** · [更新、验证与校验值](../releases/v1.1/save/README.md)

沿用 `SAVE_A2_HBLANK_SR2.nds` 的 Save、H1 和 SR2 路径。在 ARM7 加入 A20 对应的 Direct Sound 采样及波形声道改进。ARM9 和 ARM9i 与 H1＋SR2 对照逐字节一致。电脑回放覆盖 NR32、彩幽市和软重启。

## G1S：音频 DMA 回绕移植

把 patch 线上 G1 的 m4a PCM DMA 回绕移植到 slot2save，源码差异仅 `DmaTransfer.c`。控制条件和声音修复详见原材料。

用户实机记录：NDSL、save 模式，切场景“咔”声消失。没有把这条反馈扩充为所有音频、保存往返或所有游戏都已测试。2026-11-01 用户实机确认正常（火红、绿宝石）。证据等级是用户反馈，不写成全面兼容。其他烧录卡/游戏、实机 FPS、故障注入，以及保存往返，仍未据此确认。

- [PR #2](https://github.com/chr5122/GBARunner3-slot2patch-review/pull/2)
- [中文 README](archive/early-review/g1s_dma_wrap/README.md)
- [源码差异：slot2save → G1S](archive/early-review/g1s_dma_wrap/g1s_vs_slot2save.diff)
- [冻结构建记录](archive/early-review/g1s_dma_wrap/BUILD_INFO.json)

## G1S+B3：短跳转优化移植

在 G1S 上移植与 patch B3 相同的 Thumb BX 快捷处理。它是独立的 save 构建，不能把 patch B3 的 NDS 或实测结论直接套过来。

已有电脑模型记录：

| 固定绿宝石 BPEJ v1.13 首次翻卡 | 八地址配置 | 关闭 JIT |
|---|---:|---:|
| G1S 控制包 | 63 帧 | 41 帧 |
| G1S+B3 | 41 帧 | 41 帧 |

模型中 SD 写入和存档变更为零；因此这里没有保存功能验收。第二/三次翻卡、完整动态 JIT、RTC、声音和其他游戏的范围，以各自产物记录为准。最新用户实机状态见 [统一状态页](archive/STATUS.md)。2026-11-01 用户实机确认正常（火红、绿宝石）。证据等级是用户反馈。上述分项，以及其他烧录卡、实机 FPS、故障注入，仍未覆盖。

- [PR #3](https://github.com/chr5122/GBARunner3-slot2patch-review/pull/3)
- [G1S+B3 中文 README](archive/early-review/g1s_b3_thumb_bx/README.md)
- [模型结果](archive/early-review/g1s_b3_thumb_bx/RESULT.md)
- [G1S → G1S+B3 源码差异](archive/early-review/g1s_b3_thumb_bx/G1S_B3_vs_G1S.patch)

## 审阅材料与运行包

PR #2、#3 已合入本仓库 main，原提交及讨论仍可查看。当前单机基线在本页上方下载，历史构建可通过 [版本表](archive/VERSIONS.md) 的完整 SHA256 区分。

G1S 的实机成功不自动证明 G1S+B3 已实机成功；同样，patch B3 的翻卡数值不能写成 save 的实测值。2026-11-01 的确认按两份产物分别记下，模型帧数仍然不是实机 FPS。
