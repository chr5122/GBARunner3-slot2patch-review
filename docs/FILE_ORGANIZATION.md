# 目录与发布维护

[首页](../README.md) · [文档导航](README.md) · [编译](BUILD.md)

| 路径 | 用途 |
| --- | --- |
| [patch/](../patch/) · [save/](../save/) | 两个内核的源码、配置和构建文件。统一启动器位于 [patch/code/bootstrap](../patch/code/bootstrap/) |
| [relay/](../relay/) · [wifi.ini.example](../wifi.ini.example) | 原生公网 UDP 中继及可公开的配置模板 |
| [celio-bridge/](../celio-bridge/) | 独立的 Celio 桥接程序、依赖锁文件及测试 |
| [slot2patch_tool_v2/](../slot2patch_tool_v2/) | 桌面补丁制作工具、分发包和按游戏代码区分的配置 |
| [.github/workflows/](../.github/workflows/) | Windows 补丁工具构建与冒烟测试 |
| [releases/](../releases/) | 旧版下载和校验值，新版附件放在 GitHub Releases |
| [docs/](README.md) · [archive/](archive/) | 当前指南和历次验证材料 |
| [NOTICE.md](../NOTICE.md) | 来源、署名与许可说明 |

## 从导出包更新主分支

1. 从最新的 `main` 开始，单独同步本次有改动的内核、配置和中继。导出目录只包含发布所需文件，**不要在仓库根目录运行带 `--delete` 的全量镜像**。
2. 保留首页导航，更新版本表、[更新日志](../CHANGELOG.md) 和 [发布说明](../RELEASE_NOTES.md)。工具、桥接、工作流、署名和历史资料独立维护。
3. 用 `git diff --cached --stat` 和 `git diff --cached --diff-filter=D --name-only` 复核范围。检查新增文件、压缩包和日志，排除个人路径、真实网络配置、密钥、游戏 ROM、BIOS 与存档。改动导航文档后同步 [校验表](DOCS_SHA256.json)。
4. 核对发布附件 SHA-256。推送后确认标签指向对应发布提交，并逐项检查下载。后续文档整理保留原标签。

[早期目录快照](https://github.com/chr5122/GBARunner3-slot2patch-review/tree/9b4c296d9a0f1275efdcabbbbfbf061b281bd042) · [v1.5 发布前的目录](https://github.com/chr5122/GBARunner3-slot2patch-review/tree/6a436a06f63e3c6c415fe1074ea3bebb5d6c03a4)
