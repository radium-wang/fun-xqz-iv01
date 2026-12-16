# 好玩的 XQZ-IV01

**改动 13 个字节，这块 3.5 英寸的小监（型号 XQZ-IV01，类型 AI-1500）就能在 Mac 上当免驱副屏。** 接一根支持 DisplayPort 视频的 USB-C 线，把开关拨到 ON，约 6 秒后就能看到 1280 × 720、60 Hz 的画面。

原厂固件要求主机通过 USB 控制接口（`054C:0E48`）反复发送 `show`，停发约一秒就会熄屏。R2 让主控根据实体开关和视频连接状态决定何时显示。两处改动都在同一个 1 KiB 扇区，保留原厂供电协商与面板时序。

[R2 免驱固件说明](firmware/r2/README.md) · [本体与 USB 协议](本体固件调查.md) · [显示、线材与供电](docs/显示与供电.md) · [按键与音频](docs/按键与音频.md) · [固件开发](firmware/README.md)

## 这次拆机查到了什么

| 问题 | 实测结果 |
|---|---|
| [不拔线能进引导模式吗？](docs/FLIP与引导模式.md) | R4 运行中按住 FLIP，Mac 发一次 `fwupdate`，约 0.43 秒后识别到 Kinetis Bootloader。视频链路还在，小监只见背光或黑屏。 |
| [主控能在屏上画图吗？](docs/面板与绘图.md) | 找到了第四档亮度的两条 24 点曲线。普通设置下也会出现白框和白屏，目前还没找到通过 SPI 指定像素位置的方法。 |
| [窄排线旁的两条线通向哪里？](docs/CN200-双面走线.html) | 将两面照片按 18 对孔心对齐，线路更可能通往音频芯片和麦克风插座。六针座本身的走线仍被遮挡。 |
| [接上 POWER 能用触控吗？](docs/触控.md) | 接电后 R4 仍没读到触控 ID。另一次 40 秒划屏实验中，24 个引脚里只有标记时间的 FLIP 按键发生跳变。 |

日常免驱显示用 **R2**。R3、R4 和临时 RAM 程序用于研究，源码和[实测记录](firmware/research/records.json)可以[离线复核](firmware/research/README.md)。

---

## 原厂固件与 R2 的区别

| 维度 | 原厂固件（Stock） | R2 免驱固件 |
|---|---|---|
| **点亮条件** | 主机每 ~400 ms 向 Bulk OUT `0x02` 发送 `show` | 实体开关拨至 `ON` + DP Alt Mode 协商就绪，开机约 4.1 秒后自动开屏 |
| **保持显示** | 1000 ms 看门狗超时即回报 `disp_off` 并断开视频 | 只要 DP 配置有效且开关为 `ON` 即保持点亮，不再依赖主机续期 |
| **实体 `ON/OFF` 开关** | 控制屏幕开关 | 拨至 `OFF` 断开 DP 视频链路。拨回 `ON` 约 5.5 秒自动恢复画面 |
| **视频与供电** | `1280 × 720 @ 60 Hz`（2 × 1.62 Gbit/s），单线 `INPUT` 供电 | 与原厂一致，`INPUT` 单线直连即可（`POWER` 口可留空），实测枚举至出画约 5.8 秒 |
| **固件改动量** | 64 KiB 原始程序 | **仅改动 13 字节**，全部位于 `0xA400–0xA7FF` 单一 1 KiB 扇区 |
| **保留的原厂能力** | PD 协商、面板时序、四档亮度、`FLIP` 事件、USB 音频 | 引导与安全配置、PD 协商、面板上下电时序、四档亮度调节均原样保留 |
| **已知边界** | 离开保活脚本无法常亮 | USB 麦克风（`054C:0E49`）仍受原厂 `show` 标志控制。`FLIP` 键仍发送 USB 事件，不自动翻转电脑桌面 |

---

## 快速上手

### 用原厂固件试屏和线材

原厂固件可以用仓库里的脚本点亮。在安装了 Python 3 和 Homebrew 的 Mac 上，从仓库根目录运行以下命令。

```sh
brew install libusb
./点亮小监.command
```

把小监的 **INPUT** 直连电脑，POWER 留空，开关拨至 ON，松开 FLIP。脚本每 400 毫秒发送一次 `show` 并显示 `disp_on`、`flip` 等事件。按 Control+C 退出时发送 `stop`。

收到 `disp_on` 只能说明控制消息已送达。如果系统没有识别到显示器，先用已知能传视频的线复测。[线材与链路对照](docs/显示与供电.md)记录了同一根细线正反插都没有画面的情况。

---

### 刷入 R2 免驱固件

> [!WARNING]
> **硬件匹配与刷写风险提示**
> - R2 基于主板版号 **`D-911-030-01`**、主控 **`MKL27Z64VFM4`**（`IC301`）制作并实机验证。
> - **仅当本机的 64 KiB 原厂备份和当前整片读数的 SHA-256 都与下方原厂基准值完全一致时，才可采用 `0xA400` 单扇区写入流程。** 若设备开启了读保护（`FlashSecurityState != 0`）或哈希不符，请立即停止操作，切勿解锁或整片擦除。
> - 仓库不提供自动刷写脚本，需自备支持 NXP Kinetis ROM USB HID 协议的读写工具。完整检查清单请务必先阅读 **[R2 刷写与校验指南](firmware/r2/README.md)**。

1. **按住 `FLIP` 免焊进入片内 ROM 引导模式**
   将 `ON/OFF` 拨至 `ON`、`POWER` 留空，拔掉 `INPUT` 等待约 5 秒。**按住中间的 `FLIP` 键**，将 `INPUT` 接回电脑，约 3 秒后松手。此时 USB 身份从 `054C:0E48` 切换到 **`Kinetis Bootloader`（USB HID `15A2:0073`）**（原厂 `FOPT = 0x3D` 启用了外部 `BOOTCFG0` 启动选择）。

2. **双份读取并校验原厂 64 KiB 备份**
   核对 ROM 属性（样机为 `K1.1.0`，`FlashSecurityState = 0`，扇区大小 `0x400`）。使用 `ReadMemory` 从 `0x00000000` 独立读取两份 65,536 字节镜像，确认两份内容逐字节一致后，再用以下命令离线核对哈希。
   ```sh
   python3 -B firmware/r2/verify.py --original my-original.bin
   ```

3. **提取并写入 `0xA400–0xA7FF` 单扇区（1,024 字节）**
   校验通过后，用以下命令提取 1 KiB 扇区。不要从 `0xA400` 开始写入整份 64 KiB 镜像。
   ```sh
   python3 -B firmware/r2/verify.py --original my-original.bin --sector r2-a400.bin
   ```
   调用 ROM 的 `FlashEraseRegion` 擦除 `0xA400` 起始的 `0x400` 字节，再用 `WriteMemory` 将 `r2-a400.bin` 写回 `0xA400`，其余 63 个扇区保持原厂不动。

4. **冷启动整片回读复核**
   受 [NXP 勘误 e8595](https://www.nxp.com/docs/en/errata/KINETIS_L_1N87M.pdf#page=3) 影响，同一引导会话可能读回缓存旧值。写入完成后必须**完全断电**，重新按住 `FLIP` 进入引导模式读回整片 65,536 字节，再用以下命令复核。
   ```sh
   python3 -B firmware/r2/verify.py --original my-original.bin --readback my-readback.bin
   ```
   确认 `PASS` 后断电，松开所有按键重新接入 `INPUT`，约 6 秒即可免驱点亮。

| 镜像名称 | 大小 | SHA-256 |
|---|---:|---|
| 原厂 `IC301` 备份基准 | 65,536 B | `595001986774075fb5f0c27a2fbb2a5155b8975d5df815884861fda7dbe3e32e` |
| `XQZ-IV01_auto_display_r2.bin` | 65,536 B | `d7089e18f821b2e5e98f875ec0fc70888dc8d83d3b3308b8b1c132778b1f1c81` |

---

## 这 13 个字节改了什么

**PTN3460BS** 负责将 DisplayPort 视频流转换为面板所需的 LVDS 信号并模拟 EDID。**KL27（`IC301`）** 负责 USB 通信、PD 替代模式状态跟踪与面板开屏控制。

原厂显示判断用寄存器 `r5` 保存状态结构的基址，主要读取三个字段。

- `[r5 + 60]` 记录实体 `ON/OFF` 开关状态
- `[r5 + 61]` 记录 USB `show` 请求标志（由 `0xA762–0xA780` 处的 1000 ms 超时逻辑清零，同时被音频支路复用）
- `[r5 + 64]` 记录 USB-C DisplayPort Alt Mode 配置完成标志

R2 不修改共用的 1000 ms 计时初值，也不移动任何函数地址，仅在 `0xA400–0xA7FF` 扇区内原地替换两处 Thumb 判断指令。这两处共覆盖 16 字节，实际变化 **13 字节**。

| 偏移范围 | 原厂逻辑 | R2 修改后逻辑 | 改动字节 |
|---|---|---|---:|
| `0xA7BA–0xA7C7` | 检查 `[r5 + 60]`（开关）与 `[r5 + 61]`（`show` 标志）均为非零才启动显示 | 改为检查 `[r5 + 60] & [r5 + 64]`（开关 `ON` 且 DP 已配置），并调用原厂毫秒计数器判断 `ms >> 12 != 0`（上电满 **4,096 ms** 后才允许开屏，消除早期 R1 上电瞬态引起的背光闪烁与集线器重连） | 12 B |
| `0xA7F6–0xA7F7` | `adds r3, #61` 依赖 `[r5 + 61]` 维持显示，停发 `show` 满 1 秒即熄屏 | `adds r3, #64`（`3d 33` → `40 33`）改为检查 `[r5 + 64]`，只要 DP 配置有效即维持画面 | 1 B |

可在任意安装了 Python 3 的电脑上运行 `python3 -B firmware/r2/verify.py`，从仓库留存的原厂备份离线重建 R2 并复核上述 13 字节差异。该状态判断亦通过了 QEMU 指令级模拟（覆盖 64 组启动时间、开关、DP 状态与主机请求组合）。

---

## 硬件架构与拆机测绘

```mermaid
flowchart LR
    INPUT["USB-C INPUT (视频 / 数据 / 供电)"] --> MUX["IC201: CBTL02043ABQ (高速差分选路)"]
    MUX -->|"DP 2x 1.62 Gbps"| BRIDGE["IC204: NXP PTN3460BS (DP 转 LVDS 桥片, I2C1 0x20)"]
    BRIDGE -->|"CN201 宽排线"| PANEL["3.5 英寸 1280x720 60Hz LCD"]

    INPUT -->|"USB 2.0"| HUB["IC300: TI TUSB2036 (USB 集线器 0451:2036)"]
    HUB -->|"下游口 1"| MCU["IC301: NXP MKL27Z64VFM4 (Cortex-M0+, 64KB Flash)"]
    HUB -->|"下游口 2"| AUDIO["IC302: VIA Labs VL631-Q4 (USB 音频 054C:0E49)"]

    SUB["按键板 D-911-031-01 (ON/OFF · FLIP · 亮度)"] -->|"CN300"| MCU
    MIC["3.5mm TRS 麦克风口"] --> AUDIO
    MCU -.->|"I2C1 控制与时序"| BRIDGE
    TOUCH["屏幕窄排线 FT7421DQY"] --> CN200["CN200 六针座，板内走线待测"]
    POWER["USB-C POWER (5V 外部供电)"] -.->|"仅 CC / 供电"| INPUT
```

| 主板 A 面（接口、集线器、音频与视频桥） | 主板 B 面（KL27 主控与排线座） | 屏幕窄排线与 `FT7421DQY` 丝印 |
|:---:|:---:|:---:|
| <img src="Photos/board-a.png" alt="主板 A 面" width="220"> | <img src="Photos/board-b.png" alt="主板 B 面" width="215"> | <img src="Photos/touch-flex.png" alt="屏幕窄排线" width="155"><br><br><img src="Photos/touch-ic.png" alt="FT7421DQY 芯片丝印" width="165"> |

> [!TIP]
> 克隆仓库后，在浏览器打开[整板标注](主板对照.html)、[排线座特写](docs/CN200-主板对照.html)或[双面走线图](docs/CN200-双面走线.html)。保留 `Photos/` 的相对位置，就能调节照片重叠比例，对照过孔和焊脚。

### 核心器件清单（实测主板 `MAIN D-911-030-01` / 按键板 `SUB D-911-031-01`）

| 位号 / 接口 | 型号 / 丝印 | 功能与逆向确认结果 |
|---|---|---|
| **IC301** | NXP `MKL27Z64VFM4`（`M27M6V` / `1N87M`） | 48 MHz Cortex-M0+ 主控，64 KiB Flash / 16 KiB SRAM。运行 USB 控制设备 `054C:0E48` 与显示状态机，按住 `FLIP` 上电进入片内 ROM `15A2:0073` |
| **IC204** | NXP `PTN3460BS`（DP 分支标识 `3460N1`） | DisplayPort 转 LVDS 视频桥，挂载于 `I²C1` 地址 `0x20`，负责视频转换与面板时序 |
| **IC201** | NXP `CBTL02043ABQ`（`TL02043A`） | 双通道高速差分开关，用于 USB-C 正反插高速信号选路 |
| **IC300** | TI `TUSB2036`（`0451:2036`） | USB 2.0 集线器，下游 1 号口接 `IC301`（KL27），2 号口接 `IC302`（VL631） |
| **IC302** | VIA Labs `VL631-Q4` | USB 音频编解码器，配合 `PTC7` 插头检测实现 3.5 mm 麦克风录音输入（`054C:0E49`） |
| **CN200** | 窄排线芯片 `FT7421DQY` | 6 针排线座，排线端焊有敦泰 FocalTech 触控控制器芯片（官方整机未开放触控） |

---

## 专题研究与未解线索

### 这块屏能触控吗？

> 我觉得这个应该是有触控的，但我不知道是不是我拆坏了。

窄排线上有一颗 `FT7421DQY`。我们在显示总线上检查了两轮，每轮 112 个地址，回应的都是视频桥 `0x20`。切换 PTE30 的弱拉方向能改变主控端读数，排线端的电压和复位状态仍需实测。拆机前没有触控通信记录可对照。

[排线和地址位图](docs/触控.md) · [引脚实测与划屏记录](docs/CN200-实测.md) · [实验源码](firmware/research/)

### 按键、音频与相机应用

- **按键映射、画面硬件翻转与 USB 麦克风条件**（[按键与音频](docs/按键与音频.md)）
  记录了三枚实体控件对应的 KL27 引脚（`PTA18` / `PTA4` / `PTA19`）、四档亮度循环表（`0xFBA1`，注意「增强档」会同时改变对比度），以及原厂固件 `Test` 分支中通过面板命令 `0x36`（`36 C3` / `36 83` / `36 43`）直接在设备端翻转画面的代码线索。同时解释了为何刷入 R2 自动亮屏后，外接 3.5 mm 麦克风仍需收到 `show` 置位 `0x20000659` 才会枚举出 `054C:0E49` 录音设备。
- **双 USB-C 接口分工与 PD 供电细节**（[显示、线材与供电](docs/显示与供电.md)）
  实测对比单接 `INPUT`、单接 `POWER`（仅见 CC 连接，无 USB 数据或 DP 视频）与双口同接的行为差异，记录了外接 `POWER` 供电时 Mac 前 20 秒的电源角色切换日志及 EDID 时序参数。
- **Xperia 系统分区与相机 APK 交叉取证**（[CameraEvidence/](CameraEvidence/)）
  对 Xperia PRO-I、1 IV、1 V、1 VI 多版本 `Photo Pro`、`Video Pro`、`ExtMonitorApp`、`ServiceMenu` 与线刷包分区的 DEX 字节码及二进制核查记录，定位了 `UsbConnectionManager` 的 400 ms `show` 轮询实现，在已检查的样本中没有找到小监本体固件。

---

## 仓库目录结构

```text
.
├── 点亮小监.command             # macOS 原厂固件保活点亮与线材测试脚本（基于 libusb）
├── 主板对照.html                # 离线交互式 A/B 面主板芯片、过孔与链路标注视图
├── 本体固件调查.md              # 拆机识别、FLIP 引导备份、USB/PD 描述符与多平台实测总录
├── firmware/
│   ├── r2/                      # 【免驱正式版】R2 64 KiB 镜像、SHA-256 与离线复核/扇区提取脚本 verify.py
│   ├── research/                # TouchR3 / TouchR4 触控探测实验、PTE30 SRAM 全地址扫描与 QEMU 冒烟测试
│   └── *.h, test_*.c, check.sh  # 独立可移植的 C11 自动显示与单指触控状态机原型（离线测试与 M0+ 编译检查）
├── docs/
│   ├── 显示与供电.md            # EDID 时序、INPUT/POWER 双口分工、USB-C 线材对比与供电切换记录
│   ├── 按键与音频.md            # 按键引脚表、长按改键与硬件翻转线索、VL631 麦克风录音机制
│   ├── 触控.md                  # CN200 排线特写、FT7421 寻址分析与 112 地址位图实测结果
│   ├── FLIP与引导模式.md       # 运行中进入 ROM、视频链路和外接供电对照
│   ├── 面板与绘图.md           # SPI 数据、亮度曲线和白屏对照
│   ├── CN200-实测.md           # 走线、GPIO 采样和触控初始化时序
│   ├── CN200-双面走线.html     # 实拍照片叠加、过孔与焊脚投影
│   └── CN200-主板对照.html      # CN200 / CN300 六针排线座局部焊脚交互对照视图
├── Backups/                     # 本机实读校验的 IC301（KL27）64 KiB 原厂固件备份与 SHA-256
├── Photos/                      # 主板 A/B 面高清透明抠图及屏幕触控窄排线、FT7421DQY 丝印特写
└── CameraEvidence/              # Xperia 相机应用样本、DEX 偏移索引与售后升级渠道核查笔记
```

---

## 致谢与声明

- 原厂 USB 控制协议（`show` / `stop` / `flip` 及音频设备触发条件）的前期参考来自 [artizirk 的公开研究记录](https://github.com/artizirk/sony-xqz-iv01)。
- 本项目为针对自有硬件的独立逆向研究与实验记录，与各商标持有人无关。刷写固件存在设备无法启动的风险，请务必在确认硬件版号、完成双份原厂备份并严格通过 SHA-256 校验后再执行操作。
