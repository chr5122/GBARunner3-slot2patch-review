# 材料整理与维护约定

## 怎么提交和发布

- 开发时每个功能或修复保留独立提交。审阅材料写明基线、改动和验证结果，可单独提交上游 PR。
- 到可供用户下载的节点再编整合版本。版本目录集中放两种程序、配置、对应源码、SHA-256 与验证范围，首页链接到该版本的下载入口。
- 新版本从上一整合版列出变化，版本沿革记录中间测试编号。相同显示版本号的构建用日期和哈希区分。
- 社区版编号从 Wokann 基线的 1.0 起算。1.1 对应 A20 单机版，1.2 增加 RFU，1.3 增加虚拟有线，1.4 Online 对应公网联机。[版本编号](VERSION_HISTORY.md#版本编号)

## 早期整理记录

**2026-11-02 社区 PATCH 主线已整合 H1＋SR2**（含跨行状态一致采样加固）。[整合记录](archive/early-review/h1_sr2_mainline/README.md) · [完整源码](https://github.com/chr5122/GBARunner3/tree/65866604e5fd4e90c51eb32e6ea34bb251d075c4)。H1/SR2 分别有用户实机成功反馈；最终组合通过电脑回归，仍待实机复测。A2 未加入，save 线本轮未改。

初始约定：2026-10-30。当前材料合并状态见下文及[版本沿革](VERSION_HISTORY.md)。

## 结构

- 根 README：patch/save 双入口、工具与历史导航。
- PATCH、SAVE：各自的模式、父本、功能与材料。
- VERSIONS：准确区分二进制和补丁父本。
- STATUS：后续模型/实机反馈，不回填构建时 JSON。
- REVIEW：PR 和源码阅读入口。
- TOOLS：电脑工具包、源码、配置与验证范围。
- VERSION_HISTORY：各功能演进、固定提交和整合记录。
- HISTORY_D2_README：整理前首页的可阅读存档；archive/README_D2_G1.original.txt 保留原始完整字节副本。

早期源码、补丁、构建 JSON 和历史报告已归入[早期归档](archive/early-review/README.md)，旧路径可从[固定快照](https://github.com/chr5122/GBARunner3-slot2patch-review/tree/9b4c296d9a0f1275efdcabbbbfbf061b281bd042)查找。2026 年 11 月初，PR #2、#3、#5 已合入 main，早期工具 PR #4 已关闭，原分支和提交保留。整合前 main 另保留在 `archive/main-before-consolidation-20261101`。这取代了初始“#2/#3 继续待审、不合并”的仓库内部安排；上游作者审核状态不因此改变。

## 指纹规则

[归档的 `SHA256.json`](archive/early-review/SHA256.json) 保存 D2/G1 的历史记录；其中 `current/` 指的是当时追加 G1 材料的快照，不再被解释为全部活文档的实时摘要。

[`DOCS_SHA256.json`](DOCS_SHA256.json) 记录整理后 main 导航文档的当前 SHA256；涵盖首页、工具入口、版本沿革和历史归档索引。该清单不包含自身，避免自引用。PR 分支自己的 README/清单另行核对。

构建时 `hardware_tested:false`、`uploaded:false` 等字段按写出时的含义保留，不因为后续反馈而改写二进制证据。

## 来源

GBARunner3 基础项目来自 Gericom 和原项目贡献者；Wokann 的相关分支提供 Slot-2 save/patch 工作。本仓库记录 CHONG 512 的社区实验和整理，原材料中其他整理者的署名保留。原文件版权和许可证说明不因导航整理而改变，见根 NOTICE。

## 尚待补齐

- 当前 patch/save 候选的保存、重启、原生 GBA 存档互通分项记录；设备侧文件哈希如有可补。
- 2026-10-31 已记录用户两模式实机体验良好的后续反馈；本地候选包和源码快照已固定，公开下载与正式 Release 尚未创建。
- 2026-11-01 已追加各版本用户实机确认正常（火红、绿宝石）。证据等级是用户反馈。其他烧录卡/游戏、实机 FPS、故障注入，以及保存/重启/原生读档分项，仍未覆盖。
- R1 可公开复建的完整前置材料。
- B3 其他游戏及完整动态 JIT 的回归记录。
- 真正运行包、安装教程与正式发布流程需按对应版本单独整理；本仓库仍以审阅材料为主。


## 当前代码入口

材料主线为本仓库 main；可编译 PATCH 整合源码在 [chr5122/GBARunner3 的 community/slot2patch](https://github.com/chr5122/GBARunner3/tree/65866604e5fd4e90c51eb32e6ea34bb251d075c4)。该固定源码包含完整 R1 前置等继承代码，旧材料“尚缺完整 R1 前置”按历史含义保留；新构建使用固定源码，不要求机械叠加旧 diff。
