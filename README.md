# 好玩的 XQZ-IV01 · fun-xqz-iv01

XQZ-IV01 小监的拆机和 USB 实测记录。样机主板 D-911-030-01，主控为 NXP Kinetis MKL27Z64VFM4。

**按住中间的 FLIP 键连接 INPUT，可以进入 Kinetis Bootloader。** 这台样机的 64 KiB 程序 Flash 已独立读取两次，两份数据逐字节相同。退出后 USB 设备恢复正常。尚未做擦写或回刷验证。

[进入引导模式](#进入和退出引导模式) · [在 Mac 上点亮](#在-mac-上点亮小监) · [拆机图](Photos/) · [自动显示和触控](firmware/)

## 固件进度

[控制骨架](firmware/monitor.h)将自动显示和单指触控接入同一个处理循环。接入视频源后先允许接收端建立链路，有有效画面后再开屏。触控默认自动识别。固件骨架不接管充电协商，也不更改面板上下电时序。

在仓库根目录运行 `./firmware/check.sh` 可执行模拟测试并检查 Cortex-M0+ 编译。板级适配和实机验证仍待完成。仓库中唯一的小监程序镜像是原厂备份。

| 资料 | 位置 |
| --- | --- |
| 启动记录、硬件与 USB 协议 | [本体固件调查](本体固件调查.md) |
| 可切换标注的主板对照 | 本地打开 `主板对照.html`，保留相邻的 `Photos/` 目录 |
| 显示状态机、自动触控与测试 | [firmware](firmware/) |
| 相机应用与系统分区样本核查 | [CameraEvidence](CameraEvidence/) |

## 主板与触控排线

| A 面 · 接口和视频桥 | B 面 · KL27 主控 | 屏幕窄排线 |
|:---:|:---:|:---:|
| <img src="Photos/board-a.png" alt="主板 A 面" width="216"> | <img src="Photos/board-b.png" alt="主板 B 面" width="210"> | <img src="Photos/touch-flex.png" alt="触控排线" width="180"><br><br><img src="Photos/touch-ic.png" alt="FT7421 芯片丝印" width="164"> |

全尺寸透明 PNG 保存在 `Photos/`。照片按实物轮廓抠出，保留原始比例和丝印。两面拍摄方向相反，可用中间圆孔、按键板和 USB-C 口对齐。

**触控实验**　窄排线上的芯片顶标可读作 FT7421DQY。原厂系统未提供触控功能。实验源码默认检测兼容控制器，有有效触点就上报，没检测到就照常显示，无需手动开关。目前只有离线测试通过，未在样机上读到触点。下面的原厂 dump 没有加入这些改动。

## 原厂程序

未修改的 64 KiB 备份和校验文件保存在 `Backups/`。

| 项目 | 实测结果 |
| --- | --- |
| 普通 USB 模式 | XQZ-IV01 · `054C:0E48` |
| ROM 引导模式 | Kinetis Bootloader · `15A2:0073` · USB HID |
| 引导程序版本 | K1.1.0 |
| 程序 Flash | 65,536 字节，地址 `0x00000000–0x0000FFFF` |
| SRAM | 16 KiB |
| SHA-256 | `595001986774075fb5f0c27a2fbb2a5155b8975d5df815884861fda7dbe3e32e` |

在仓库根目录运行以下命令可验证文件。

```sh
cd Backups
shasum -a 256 -c XQZ-IV01_IC301_KL27_20261216_original.bin.sha256
```

这份镜像仅覆盖 IC301 的程序 Flash，未包含视频桥等其他芯片的独立配置。它保留了原厂显示逻辑。没有验证过跨设备恢复。

## 进入和退出引导模式

1. 将 ON/OFF 拨到 ON，POWER 留空，断开 INPUT 约 5 秒。
2. 按住中间的 FLIP 翻转键，将 INPUT 接到电脑。本次实测插入约 3 秒后松手。
3. 在 USB 设备列表里确认出现 `Kinetis Bootloader`。黑屏本身不能证明进入成功。
4. 结束读取，关闭访问设备的工具。拔掉 USB，松开全部按键，再用 INPUT 正常连接。

[NXP KL27 参考手册第 86–88 页](https://www.nxp.com/docs/pcn_attachments/16957_KL27P64M48SF2RM.pdf#page=86)说明了芯片的启动选择。上述按键方法来自本机实测。

## 在 Mac 上点亮小监

使用支持视频的 USB-C 线直连 INPUT，开关拨至 ON。安装 Python 3 和 Homebrew 的 libusb 后运行 `点亮小监.command`。

```sh
brew install libusb
./点亮小监.command
```

脚本每 400 毫秒发送一次 `show`，按 Control+C 停止。原厂程序在最后一次 `show` 后约一秒会返回 `disp_off`。协议参考 artizirk 对 XQZ-IV01 的公开记录。

### 选线实测

USB 能回复 `disp_on` 只说明小监接到了显示请求。视频还需要 DisplayPort 信号通路。可用线在本机建立了两条 1.62 Gbit/s 的通道。另一根线两种插入方向都收到了 `disp_on`，却没有视频链路。建议选择明确标注支持 DisplayPort 视频输出的 USB-C 线，单看外径或充电瓦数无法确定。

这是独立硬件研究项目。原厂程序、应用和商标归各自权利人所有。
