# XQZ-IV01 在 Xperia 手机固件中的线索

2026-12-16 · 找到了手机控制小监的 USB 代码，暂未找到可确认属于小监本体的镜像、备份工具或升级流程。没有向设备写入数据，也没有安装这些 APK。

## 最有用的发现

- Xperia PRO-I 的 Photo Pro 和 Video Pro 都有 `subdisplay` 控制代码。发出的 `show`、`stop` 和收到的 `disp_on`、`disp_off` 与[实机记录](../本体固件调查.md)一致。单次点亮约一秒后自动关闭，现有证据只说明手机能控制显示，无法证明手机能改写这个超时。两包的类、方法偏移和校验值见 [PRO-I 核查记录](PRO-I相机包核查.md)。
- 另外四个 APK 也同时出现 Vlog Monitor、`subdisplay`、`bulkTransfer`、`disp_on` 和 `disp_off`。它们是 1 IV 的 Photo Pro、1 V 的 Photo Pro 和 Video Pro，以及 1 VI 的相机应用。没有找到和小监对应的刷写文件。
- 在 PRO-I、1 V、1 VI 的升级中心中，`ExternalFirmwareInstaller.performExternalFirmwareInstall` 的 DEX 方法均引用 `RecoverySystem.verifyPackage`、`UpdateEngine.bind` 及 A/B 更新包的长度与偏移读取方法。这里处理的是 Android 系统更新包。没有找到这段代码向小监传送固件的证据。
- PRO-I 的 `vendor/camera/VOYAGER_SENSOR_FW_2021090101.bin` 有 309,552 字节。同一系统有 `….sensormodule.voyager_imx478.bin` 和同名调校文件，从命名判断更可能属于手机相机传感器。游戏配件设置中的型号为 `XQZ-GG01`。外接监视器应用、USB 音频、USB 用户界面和 MTP 更新组件中也未发现可以归属到 XQZ-IV01 的升级包。
- 受检 APK 中以 `.bin` 结尾的条目仅见 `DebugProbesKt.bin`。两份 PRO-I 样本里它是 Java 类文件。另一个共同资源 `res/4C.raw` 对应 `R.raw.data1`，仅 1,456 字节，用途未确认，不能据此认定为小监固件。

## 来源与复核范围

原厂的帮助指南列出了六款兼容手机。原厂中国的兼容说明提示更新手机软件。香港和新加坡的配件下载页本次查询均无可下载固件。按型号、USB 编号 `054c:0e48` 及中、英、日文维修和升级关键词检索，也未找到公开的本体升级工具。

以下六份第三方系统提取清单共 63,573 行，含跨版本重复项。点击机型可查对应的文件清单。扫描了路径中的型号、协议名、固件和更新相关命名，并选出 21 个 APK 和 3 个相机相关二进制文件做静态检查。[样本索引](样本索引.tsv)包含每个文件的路径、来源、大小和 SHA-256。只保留两份 PRO-I 相机 APK 供复核，未验证其原厂签名，请勿作为安装包使用。

| Xperia | Android | 系统版本 | 清单行数 | 检查的 APK 数 |
|---|---|---|---:|---:|
| PRO-I | 13 | 61.2.F.0.256 | 10519 | 7 |
| 1 IV | 13 | 64.1.A.0.941 | 11107 | 2 |
| 1 V | 13 | 67.0.A.4.79 | 11246 | 0 |
| 1 V | 14 | 67.1.A.2.112 | 11585 | 7 |
| [1 V docomo](https://github.com/RandomPush/docomo_pdx234_docomo_dump/blob/sssi-user-13-67.0.B.4.23-1-release-keys/all_files.txt) | 13 | 67.0.B.4.23 | 9962 | 0 |
| 1 VI | 15 | 69.1.A.2.227 | 9154 | 5 |

另查了 Xperia 5 IV 和 5 V 的 LineageOS 专有文件清单。这两份只覆盖移植系统所需的部分文件，未见小监型号或 Vlog、subdisplay 命名。

以上没有逐分区解包原厂原始刷机包，也未完整反编译所有程序。仍无法排除其他地区版本、未标明用途的内嵌数据、联网下发的更新或维修专用包。后续最有价值的线索是明确标注 XQZ-IV01 的维修升级工具或含有该设备标识及升级流程的配件包。
