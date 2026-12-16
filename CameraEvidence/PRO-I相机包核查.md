# Xperia PRO-I 相机包核查

2026-12-16，来源为 Jiovanni-dump 的 PRO-I 公开系统提取树。两个 APK 仅作静态分析，均未安装或运行。未找到可识别的 XQZ-IV01 固件镜像或升级流程。

| 证据 | Photo Pro | Video Pro |
|---|---|---|
| 清单字符串 | Photo Pro 1.3.2.A.1.0 | Video Pro 1.2.1.A.2.1 |
| 条目数 / DEX 数 | 1290 / 2 | 1425 / 3 |
| 小监实现 | classes.dex | classes2.dex |
| UsbConnection 构造函数，show / stop | 0x4a023c | 0x35a910 |
| UsbConnectionManager 构造函数，disp_on / disp_off / flip | 0x4a1ca4 | 0x35c290 |
| sendDataBulk / receiveDataBulk | 0x4a04c4 / 0x4a00b4 | 0x35ab7c / 0x35a788 |
| SHA-256 | 7253816bb8b1fa97470b79247f07872dd7017201bddc9d55aeec2878ca5438f1 | 639c73ca40e54e7ce4895d497ccef8604326cff4ab160d96698ae4305e698daa |
| Git blob | d625cbf388644a1fae976aafe8a9a4531b5ed3fc | c1348600ec3cf0ac5a68736264e7d63ebc27cf67 |

偏移量指解压后的 DEX 内 code_item 起点。两包都只有一个以 .bin 结尾的文件 DebugProbesKt.bin，1728 字节，魔数 CAFEBABE，属于 Java 类。Video Pro 的 BOOTLOADER 常量引用落在 Apache Commons Logging 的 LogFactory 和 LogFactoryImpl。两包都存在相同的 1456 字节 res/4C.raw，用途未确认。16 个 .so 条目中未命中 disp_on、disp_off、subdisplay、firmware、bootloader 或 xqz-iv01 明文。

两份 APK 均通过 ZIP CRC 检查，META-INF 内证书 SHA-256 同为 BC01A8CD9E5D87854F6DC4C84AED49EDC34AC196C00B89623CEA6CCBBDEA627B。JDK 17 jarsigner 对旧签名算法不予验证，无法据此证明原厂完整性。环境缺少 REA 的 JADX JAR，采用直接解析 ZIP、DEX 字符表、类数据和指令引用的方式核查。未作完整反编译，不能排除混淆、内嵌或网络获取的载荷。
