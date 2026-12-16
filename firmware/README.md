# XQZ-IV01 自动显示控制逻辑

这是可以移植到设备端的 C11 逻辑，目前只做了离线验证。没有目标板驱动、引脚定义、启动代码或可刷写镜像。电脑不需要运行这里的代码来控制小监。

[单指触控](TOUCH.md)默认自动检测，没有可用控制器时，原有显示流程继续运行。

## 为什么先开视频通路

本机接在 Mac 的 3 号 USB-C 口时，未发送 `show` 的一次只读快照同时出现了以下记录。

- USB 设备树可见 XQZ-IV01。端口的 `TransportsProvisioned` 包含 CC、USB2、DisplayPort，`DisplayPortPinAssignment` 显示 Yes。
- `HPDAsserted` 为 No，`SinkCount` 为 0，`LinkRateDescription` 为 No Link。

[此前的点亮测试](../本体固件调查.md)显示，连续发送 `show` 后才观察到视频链路，停发约一秒会收到 `disp_off`。因此先依据 USB-C 视频通路是否已获准来启动接收端。若等到已有视频才启动，信号源可能一直发现不了显示器。Mac 的属性只作为观察证据，板上能读到哪些信号仍待核实。

## 如何接入板级程序

以 `XQZ_OFF` 启动，向 [xqz_next](auto_display.h) 传入上次请求和当前输入。板级程序应在输入发生变化时调用，仅在返回的请求变化时切换硬件状态。对掉电、断线和关机事件优先处理。

| 请求 | 板级程序预期行为 |
|---|---|
| `XQZ_OFF` | 按原有时序停止显示。保留独立的充电、保护和 USB-C 协商逻辑 |
| `XQZ_PATH_ONLY` | 启用或保持视频接收通路，等待信号。暂时丢失视频时保留通路以便恢复 |
| `XQZ_DISPLAY` | 允许显示当前有效画面，由板级驱动或桥接芯片负责面板和背光时序 |

`input_attached` 仅对应 INPUT。`dp_configured` 取自板级 USB-C 协商状态，不能用 HPD 高电平或视频帧代替。`power_good` 指小监本地电源稳定，和 Mac 是否显示正在充电无关。`fault` 要保留到原有保护逻辑允许恢复时为止。

每次关闭通路后，驱动须作废旧的视频状态和排队回调。重新启用时应重新取样，只把本次通路确认有效的信号交给 `video_valid`。首次启动只请求开启通路。此模块没有 `show` 看门狗，未实现原厂应用的手动控制协议。

## 验证

在当前目录、安装了 Homebrew LLVM 的 Apple Silicon Mac 上可以直接运行[测试](test_auto_display.c)。中间代码通过管道传输，不生成镜像。

```sh
set -o pipefail
/opt/homebrew/opt/llvm/bin/clang -std=c11 -O0 -Wall -Wextra -Werror -pedantic -emit-llvm -c test_auto_display.c -o - | /opt/homebrew/opt/llvm/bin/lli -
```

测试覆盖 3 种上次请求与 64 种输入组合，另模拟只接供电、无视频的 USB 连接、启动、连续 6000 次无主机指令的采样、视频丢失与恢复、带外接电源拔线、重连、五次供电中断以及开关关闭。采样次数不代表真实经过时间。供电中断是模拟条件，未对小监本地电源轨做实测。

## 上板前需要的证据

1. 本机已取得主板两面照片和原厂备份。主控为 KL27，视频桥为 PTN3460BS。
2. 按住 FLIP 上电可读取本机程序 Flash。备份已校验，恢复能力尚未验证。
3. 根据实物验证开关、供电保护、USB-C 接入、视频状态和面板时序。先保留原有供电与显示驱动，只变更自动启停条件。若这些驱动无法复用，需另行开发并在备用板上验证。

[NXP PTN3460 手册第 13–15 页](https://www.nxp.com/docs/en/data-sheet/PTN3460.pdf#page=13)说明了视频桥的外部控制与面板时序。[NXP 提供的 F2 更新工具](https://community.nxp.com/t5/Other-NXP-Products/PTN3460-Support/m-p/2415585/highlight/true)针对 PTN3460IBS，未验证适用于这台小监，不能用它代替原厂控制器的固件。
