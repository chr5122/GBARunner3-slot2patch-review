# 编译与调试指南

本文说明如何从 `releases/v1.3/GBARunner3-v1.3-source.tar.gz` 复现编译 Patch 版与 Save 版 `.nds` 程序，以及如何做基本检查与双机联机调试。

## 1. 环境准备

需要一套标准 **devkitPro / devkitARM** 工具链（含 `arm-none-eabi-gcc`、`ndstool`、`libnds` 与仓库自带的 `libtwl`）：

```bash
export DEVKITPRO=/path/to/devkitPro
export DEVKITARM="$DEVKITPRO/devkitARM"
export PATH="$DEVKITARM/bin:$DEVKITPRO/tools/bin:$PATH"
```

## 2. 解压并编译双版本

解压源码包后，目录内包含 `patch` 与 `save` 两套完整工程（每个工程下均为 `code/core/arm7`、`code/core/arm9`、`code/bootstrap`）：

```bash
tar -xzf releases/v1.3/GBARunner3-v1.3-source.tar.gz
```

以 **Patch 版** 为例（**Save 版** 只需把目录换成 `save`）：

```bash
# 1. 编译 ARM7（音频、无线驱动、RTC 共享时钟）
make -C patch/code/core/arm7 -j1

# 2. 编译 ARM9（GBA 核心、RFU / 虚拟有线挂钩、存档与 RTC）
make -C patch/code/core/arm9 -j1

# 3. 打包生成最终 .nds
make -C patch/code/bootstrap -j1
```

生成的目标文件位于：

- `patch/code/bootstrap/GBARunner3.nds`
- `save/code/bootstrap/GBARunner3.nds`

> 提示：修改头文件或回退文件时间戳时，建议先清理对应 `.o`（例如 `core/arm7/build/*.o`、`core/arm9/build/*.o`）再编译，避免 `make` 跳过重编。

## 3. 编译后必做的 3 项自检

在把 `.nds` 拷上实机之前，建议每次都跑以下三项快速检查：

```bash
# 1. 确认 ARM9 没有引入 ARM/Thumb 跨模式跳板（输出应为空）
arm-none-eabi-nm patch/code/core/arm9/arm9.elf | grep -E '_from_(arm|thumb)' || echo "OK: 0 veneers"

# 2. 检查 ARM9 各段体积与 __bss_end 边界
arm-none-eabi-size -A patch/code/core/arm9/arm9.elf
arm-none-eabi-nm patch/code/core/arm9/arm9.elf | grep '__bss_end'

# 3. 检查 ARM7 静态用户栈余量（__sp_usr - __bss_end__）
arm-none-eabi-nm patch/code/core/arm7/GBARunner3.elf | grep -E '(__bss_end__|__sp_usr)$'
```

## 4. 本地模拟器与实机验证建议

- **快速回归（`melonDS`）**：
  - 使用两个独立配置的 `melonDS` 实例开启本地联机，可快速验证双机启动、读档、存档哈希是否被意外改写，以及联机握手与进入联机房间流程。
- **实机验证（NDSL / 3DS）**：
  - 涉及 `LinkWifi.c`、ARM9 链接布局、Slot-2 写卡静音、三态 RTC 硬件探测或真实帧率手感的改动，必须在实机（例如 NDSL 跑 Patch 版 + 3DS TWiLight Menu++ 跑 Save 版）复测确认。
- **提 Issue / PR 建议附带信息**：
  - 使用的 `.nds` 文件名与 SHA-256、主机型号（NDSL / DSi / 3DS）、游戏版本（日版 / 汉化 / 美版）、联机模式（`L+R+X` 或 `L+R+Y`）以及具体卡住的界面或复现步骤。
