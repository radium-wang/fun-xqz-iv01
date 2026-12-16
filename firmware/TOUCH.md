# 自动识别单指触控

[实机记录](../docs/触控.md) · [实验程序](research/) · [返回固件说明](README.md)

本页介绍通用的[设备端逻辑](touch.h)和[模拟测试](test_touch.c)。设计目标是有兼容控制器就自动启用，没有就只显示画面，无需手动开关。实机 R3、R4 尚未识别到控制器，公开的 R2 显示镜像不含触控功能。

官方说明明确原机不支持触控。排线芯片疑似 FT7421，感应层、供电、连线、芯片 ID 和坐标范围仍需实测。模块没有预设本机的总线地址或 ID。

## 固件接入

- 板级驱动提供已核实的传感器参数和限时读取回调。USB 枚举前用 `xqz_touch_available` 自动识别，匹配时才附加独立 HID 触屏接口及 `xqz_touch_descriptor`。板级信息缺失时不访问总线。
- [主循环](monitor.h) 调用 `xqz_next`，更新显示请求后调用 `xqz_touch_poll`。每次 USB 会话从零状态开始。仅在 `XQZ_DISPLAY` 下读取触点，支持按画面方向交换或反转坐标轴。传输回调复制 5 字节报文入队，队列忙时优先重试抬手。
- 多指、异常帧、断联或息屏时停止上报按下，已有接触就补一次抬手。显示流程不等待触控恢复。

点数据按 [FocalTech 六字节格式](https://github.com/focaltech-systems/drivers-input-touchscreen-FTS_driver/blob/master/ft5x06.c#L52-L75)实现，尚未确认这块排线使用相同格式。输出为 [HID 单点触屏](https://learn.microsoft.com/en-us/windows-hardware/design/component-guidelines/supporting-usages-in-touch-digitizer-drivers)，宿主系统也需要支持此类输入。

在本目录运行离线测试，无需连接设备。

```sh
set -o pipefail
/opt/homebrew/opt/llvm/bin/clang -std=c11 -Wall -Wextra -Werror -pedantic -emit-llvm -c test_touch.c -o - | /opt/homebrew/opt/llvm/bin/lli -
```
