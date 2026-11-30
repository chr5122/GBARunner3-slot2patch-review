# 早期实验与审阅材料

这里保留整合前的源码阅读副本、补丁、构建元数据、测试证据和旧固件。公开审阅、比对与重现旧实验可按下面的索引查找。

| 内容 | 入口 |
| --- | --- |
| D2 自动 PRE、G1 DMA 回绕 | [早期项目首页](../../HISTORY_D2_README.md) · [实现](IMPLEMENTATION.md) · [构建](BUILD_REVIEW.md) · [测试](FIELD_TESTS.md) · [源码阅读副本](source/) |
| A17 音频试验 | [说明、固件、源码快照](audio_a17/README.md) |
| G1S 与 B3 | [G1S](g1s_dma_wrap/README.md) · [Patch B3](b3_thumb_bx_strict_ram/README.md) · [Save G1S＋B3](g1s_b3_thumb_bx/README.md) |
| H1 与 SR2 | [H1 单项](h1_window_dma/README.md) · [H1＋SR2 整合](h1_sr2_mainline/README.md) |
| 无占位 ROM 启动 | [romopt 实验](rom_gba_optional/README.md) |

早期清单中的路径与哈希以当时的快照为准。查找过去引用的根目录路径或核对迁移前的说明文件，可打开[整理前的固定提交](https://github.com/chr5122/GBARunner3-slot2patch-review/tree/9b4c296d9a0f1275efdcabbbbfbf061b281bd042)。最新固件入口见[仓库首页](../../../README.md)，功能与原审阅 PR 的对应关系见[作者审阅索引](../../REVIEW.md)。
