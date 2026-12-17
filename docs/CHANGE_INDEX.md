# 小更新索引

[仓库首页](../README.md) · [版本沿革](archive/VERSION_HISTORY.md) · [上游 PR](UPSTREAM_PRS.md) · [版本与校验值](archive/VERSIONS.md)

1.0 是本项目给卧看微尘 Patch／Save 上游基线采用的编号。下表从社区改动开始，保留开发时的小更新代号，方便按遇到的问题找原记录。各项的实机、模拟器或源码验证范围以链接中的记录为准。

## 1.1 A20 单机版

| 小更新 | 解决的问题 | 详情 |
| --- | --- | --- |
| D2 | 移除运行期周期写盘和日志刷新，减少游玩卡顿，并在启动时自动生成 PRE。 | [D2 记录](PATCH.md#d2-pre) |
| G1／G1S | 让 m4a 音频 DMA 在缓冲末尾回绕，处理切场景爆音。G1S 是 Save 移植。 | [G1 实现](archive/early-review/G1_AUDIO_POP_FIX.md) · [G1S 记录](archive/early-review/g1s_dma_wrap/README.md) |
| romopt | Patch 直接从卡带读取游戏，启动时可省去占位 `rom.gba`。 | [romopt 记录](PATCH.md#rom-optional) |
| R1 | SD 读取失败时传播错误，失败的 ROM 数据块不会进入缓存。 | [Patch 记录](PATCH.md) · [上游 PR #8](https://github.com/Wokann/GBARunner3/pull/8) |
| B3 | 加快符合条件的缓存 Thumb BX 跳转，改善训练师卡翻面等场景。Patch、Save 分别有记录。 | [Patch](archive/early-review/b3_thumb_bx_strict_ram/README.md) · [Save](archive/early-review/g1s_b3_thumb_bx/README.md) |
| H1 | 维护卡带读块时的 HBlank／窗口 DMA 时序，绿宝石洞穴光圈是观察场景之一。 | [H1 记录](archive/early-review/h1_window_dma/README.md) |
| SR2 | 修正高位 ROM 的 SWI 半字读取，处理软重启异常。 | [H1＋SR2 整合](archive/early-review/h1_sr2_mainline/README.md) · [上游 PR #10](https://github.com/Wokann/GBARunner3/pull/10) |
| A16 | 修正波形声道的采样步进，从 17 调整为 16。 | [A17 前置改动](archive/early-review/audio_a17/README.md#这版改进了什么) |
| A17 | 根据游戏定时器、SOUNDBIAS 与声道路由处理 Direct Sound，对适用的非整比输入做加权平均。 | [A17 实现与试听](archive/early-review/audio_a17/README.md) |
| A18 | 波形声道按 NR32 音量档位量化。 | [A18–A20 实验归档](../releases/v1.1/patch/README.md) |
| A19 | 播放中从一个非零音量档切到另一个档时更新波形。 | [A18–A20 实验归档](../releases/v1.1/patch/README.md) |
| A20 | 补上活动声道从静音恢复到不同档位时的波形重建。 | [A18–A20 实验归档](../releases/v1.1/patch/README.md) · [上游音频 PR #11](https://github.com/Wokann/GBARunner3/pull/11) |
| Save A20 | 把同一批音频改进移入 Save 单机基线，沿用 H1 与 SR2。 | [1.1 Save 下载与验证](../releases/v1.1/save/README.md) · [上游 PR #12](https://github.com/Wokann/GBARunner3/pull/12) |

## 1.2 RFU 本地无线

| 小更新 | 解决的问题 |
| --- | --- |
| RFU 接入 | 用掌机本地 Wi-Fi 模拟 GBA 无线适配器。 |
| RFU-Exit | 补齐交换或对战退出时的确认与收尾。 |
| RFU-JIT | 接入 JIT 无线回调与高位 ROM 缓存地址映射。 |
| PopFix | 清理 FIFO 和总音量开关切换时的残留采样，平滑过渡以减少标题页爆音。Save 独立构建通过用户实机复测。[Save 上游 PR #13](https://github.com/Wokann/GBARunner3/pull/13) |
| FlashFast | 批量读取 Flash 存档，减少标题页转到读档菜单时的卡顿。 |
| Save 音频与缓存 | 将 A16–A20 音频改进移入联机构建的 Save 线，并修复代码复制后的缓存同步。 |
| WiFiInit | 启动时等待 ARM7 无线就绪，处理 3DS 与 NDSL 互相搜不到的问题。 |
| SaveIO Guard | 校验 SD 存档的定位和读取长度，处理短读和读错。 |
| 存档自动选择 | 联机配置沿用匹配卡带优先、否则走 SD 的存档选择。 |

详见 [1.2 更新、验收与原构建哈希](archive/V1_2_HISTORY.md) 和 [11 月 20–21 日联机开发记录](../releases/v1.3/CHANGELOG.md)。

## 1.3 本地双模

| 小更新 | 解决的问题 |
| --- | --- |
| Emerald-RFU | 修正绿宝石高位 ROM 的 RFU 回调与内存映射。 |
| Hotkey | 游戏内用 `L+R+X` 开关 RFU，用 `L+R+Y` 开关虚拟有线。 |
| 红／蓝宝石虚拟有线 | 增加虚拟连线并修整收发数据布局和发送队列。 |
| 绿宝石双模 | 增加虚拟有线入口，根据游戏通信模式分流 RFU 和线缆逻辑。 |
| NDSL Patch 黑屏 | 整理 ARM9 构建，移除触发实机指令模式切换问题的跨模式跳板。 |
| 火红／叶绿虚拟有线 | 补齐日版挂钩，并为 Patch 版移除未启用的诊断代码以腾出空间。 |
| SI-Fix（r13） | 处理绿宝石及火红／叶绿在有线柜台立即报错的问题。 |
| Slot-2 写档音频 | 卡带写入期间平滑静音，减少恢复播放时的爆音，并跳过已擦除的 `0xFF` 写入。 |
| Cable-60FPS（r14） | 缩短虚拟有线收发之间的等待，改善联机房间走动卡顿。 |
| RTC 回退（r15／1.3.1） | 先支持无匹配卡带时使用主机时钟，之后补上没电或无 RTC 芯片卡带的探测。 |
| 1.3.2 | 补齐日版红／蓝宝石与美版 1.2 底座的虚拟有线适配。 |
| 1.3.3 | 补齐美版 1.0 火红／叶绿的虚拟有线适配。 |
| 11 月 26 日整合包 | 汇集上述改动，统一以 1.3 发布 Patch 与 Save。 |

具体 ROM 范围和逐项验证见 [1.3 完整更新日志](../releases/v1.3/CHANGELOG.md)，程序、配置和源码见 [1.3 下载](../releases/v1.3/README.md)。

## 1.4 原生 Wi-Fi 公网联机

[正式版](https://github.com/chr5122/GBARunner3-slot2patch-review/releases/tag/v1.4) 保留了本地双模式并加入 UDP 中继。无线适配器和虚拟连接线均有 NDSL 与 3DS 实机交换记录。[联机设置](ONLINE.md) · [早期原型](https://github.com/chr5122/GBARunner3-slot2patch-review/releases/tag/v1.4-online-prototype)

## 1.5 双内核与存档

- 单个程序根据启动参数和 Slot-2 卡带选择内核。卡带没有匹配的汉化补丁时可直接运行原版。
- 卡带 Flash 等待期间继续响应音频中断。SD 存档采用 512 字节分块和数据同步，两条路径均跳过未变化的数据。
- [发布说明](../RELEASE_NOTES.md) · [源码入口](ARCHITECTURE.md) · [下载](https://github.com/chr5122/GBARunner3-slot2patch-review/releases/tag/v1.5)

## 独立工具

[Celio Bridge 0.2.0](../celio-bridge/) 增加握手检查、数据重传和断线恢复测试。[桌面补丁工具](TOOLS.md) 用于生成卡带汉化差分。
