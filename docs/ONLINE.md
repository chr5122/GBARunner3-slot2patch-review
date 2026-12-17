# 本地与公网联机 / Multiplayer

[返回首页](../README.md) · [中继脚本](../relay/gbr3_relay.py) · [配置模板](../wifi.ini.example) · [Celio 桥接](../celio-bridge/)

## 两台掌机直接联机

请先备份双方存档，确认两款游戏、语言版本和修订号支持所选功能。两端使用同一版固件，选择相同的联机模式。

| 操作 | 按键 | 如何确认 |
| --- | --- | --- |
| 模拟 GBA 无线适配器 | `L + R + X` | 绿框，进入游戏的无线大厅或无线柜台 |
| 模拟 GBA 连接线 | `L + R + Y` | 青框，进入连接线柜台 |
| 在本地与公网之间切换 | `L + R + Select` | 公网模式会开始连接配置的热点和中继 |

**本地面对面**直接使用掌机 Wi-Fi，无需中继。**公网**需要双方都能连到同一个 UDP 中继。建议先完成联网，再在游戏内建组或加入。两个模式均需游戏适配。红宝石和蓝宝石使用连接线柜台。

## 公网配置

将 [wifi.ini.example](../wifi.ini.example) 另存为 SD 卡上的 `/_gba/wifi.ini`，用简短的 ASCII 文本保留以下五行。配置读取上限为 255 字节。

```ini
online=1
ssid=YourHotspotName
server=YOUR_RELAY_IP
port=37373
room=1234
```

- `ssid` 填各自的 2.4 GHz 热点名，最多 32 字节。当前模板没有密码字段。测试可使用隔离的临时开放热点，用完后关闭。
- `server` 替换成中继的数字 IPv4 地址。双方的 `server`、`port` 和 `room` 必须相同。请自行选择房号，示例中的 1234 仅用于演示。
- `online=1` 启动时连接。平时单机可设为 `0`，需要时用组合键切换。请勿把个人的 `wifi.ini` 提交到仓库。

**连接停在哪一步？** 粉框时检查 SSID 和频段，橙框时检查热点认证，黄框时检查 DHCP / ARP，白框时检查中继地址、端口和服务器状态。进入绿框或青框后，仍需在游戏里完成组队。

## 自建中继

在可被两端访问的主机上使用 Python 3。从仓库根目录运行以下命令，并允许对应 UDP 端口的入站流量。

```sh
python3 relay/gbr3_relay.py --host 0.0.0.0 --port 37373
```

单独下载发布附件时，在脚本目录运行 `python3 gbr3_relay.py --port 37373`。临时排查可加 `-v`，分享日志前请遮盖网络地址和房间号。

## 验证范围

[v1.4](https://github.com/chr5122/GBARunner3-slot2patch-review/releases/tag/v1.4) 记录了 NDSL 与 3DS 跨网交换。[v1.5](../RELEASE_NOTES.md) 延续这套联机功能，发布记录重点验证 NDSL 双内核启动和存档。[Celio](../celio-bridge/README.md) 另有 v1.4 实机测试记录，使用 `L + R + Y`。报告问题时请写明固件、主机、游戏修订号、联机方式、主客顺序和双方最后正常的画面。

## English

For nearby play, choose the same adapter on both systems and use the corresponding in-game counter. For online play, copy [wifi.ini.example](../wifi.ini.example) to `/_gba/wifi.ini`. Enter each console’s own 2.4 GHz hotspot name and the same numeric relay IPv4 address, UDP port and room number. Use an isolated temporary open hotspot for testing. Set `online=0` to start locally.

From the repository root, run `python3 relay/gbr3_relay.py --port 37373` on a reachable host. Allow inbound UDP on the selected port. Magenta indicates scanning, orange association, yellow DHCP/ARP, white relay handshake, and green or cyan adapter readiness. See [Celio](../celio-bridge/) for connecting to a Celio room.
