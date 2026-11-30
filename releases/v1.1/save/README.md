# SAVE A20＋H1＋SR2 单机基线

[下载 SAVE_A20_HBLANK_SR2.nds](SAVE_A20_HBLANK_SR2.nds?raw=true) · [SHA-256](SHA256SUMS.txt) · [音频源码差异](SAVE_A20_HBLANK_SR2.diff) · [SAVE 模式说明](../../../docs/SAVE.md)

在 `SAVE_A2_HBLANK_SR2.nds` 的基础上移植 PATCH A20 对应的音频改进。这个单机版不含 RFU 联机。ARM9 与 ARM9i 和 H1＋SR2 对照逐字节一致，音频差异涉及四个 ARM7 源文件。

- **Direct Sound** 根据游戏定时器及 SOUNDBIAS，在支持的采样条件下进行自适应转换。
- **波形声道（PSG3）** 按 NR32 档位量化采样，补齐播放中切换非零音量档和从静音恢复到新档位时的波形更新。
- **H1 与 SR2** 沿用现有 HBlank 窗口 DMA 时序改进及高 ROM 软重启修复。

电脑回放覆盖 NR32 测试、彩幽市及软重启。检查到 BIOS 软重启后重新进入游戏，回放期间无存档写入请求。结论限于这些用例，跨游戏和设备的实机回归仍待补充。

SAVE 版从 SD 卡读取完整 ROM。默认使用游戏代码匹配的 Slot-2 卡带存档，没有匹配卡带时使用 ROM 同名的 SD `.sav`。使用现有 SAVE 启动方式和游戏配置即可。

SHA-256 为 `13c45125b64864e4cfa2b837354db6a51190479054d33d38d304cfd1e85d60f9`。

基础 GBARunner3 来自 Gericom 及原项目贡献者，Slot-2 Save 基线来自卧看微尘（Wokann）。遵循原文件的版权与许可声明，参见 [来源与授权说明](../../../NOTICE.md)。
