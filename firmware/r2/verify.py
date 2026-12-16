"""Reproduce the R2 delta offline. Never opens a device or changes an input."""
import argparse
from hashlib import sha256
from pathlib import Path

HERE = Path(__file__).resolve().parent
STOCK = HERE.parents[1] / "Backups/XQZ-IV01_IC301_KL27_20261216_original.bin"
R2 = HERE / "XQZ-IV01_auto_display_r2.bin"
STOCK_SHA = "595001986774075fb5f0c27a2fbb2a5155b8975d5df815884861fda7dbe3e32e"
R2_SHA = "d7089e18f821b2e5e98f875ec0fc70888dc8d83d3b3308b8b1c132778b1f1c81"
START, END = 0xA400, 0xA800

# Two Thumb instruction ranges. Only 13 individual bytes differ.
CHANGES = (
    (0xA7BA, "1b78002b8ad02b003d331b78002b", "1a781b79134089d0fef7f1fc000b"),
    (0xA7F6, "3d33", "4033"),
)


def checked(path, expected):
    data = path.read_bytes()
    if len(data) != 65536 or sha256(data).hexdigest() != expected:
        raise ValueError(f"{path} 与已验证镜像不符，请停止操作")
    return data


def rebuild(stock):
    image = bytearray(stock)
    for offset, before, after in CHANGES:
        source, target = bytes.fromhex(before), bytes.fromhex(after)
        end = offset + len(source)
        if not (START <= offset < end <= END and len(source) == len(target)
                and image[offset:end] == source):
            raise ValueError(f"偏移 0x{offset:04X} 的原始指令不匹配")
        image[offset:end] = target
    return bytes(image)


def main():
    parser = argparse.ArgumentParser(description="离线检查原厂备份和免驱 R2。不会访问 USB。")
    parser.add_argument("--original", type=Path, default=STOCK, help="指定自己的 64 KiB 原厂备份")
    parser.add_argument("--readback", type=Path, help="核对断电重启后读回的整片 R2")
    parser.add_argument("--sector", type=Path, help="从已验证的 R2 提取 1 KiB 扇区到新文件")
    args = parser.parse_args()
    if args.sector and args.original == STOCK:
        parser.error("提取扇区时请用 --original 指定自己设备的原厂备份")
    try:
        stock = checked(args.original, STOCK_SHA)
        image = checked(R2, R2_SHA)
        diff = [i for i, (a, b) in enumerate(zip(stock, image)) if a != b]
        if rebuild(stock) != image or len(diff) != 13:
            raise ValueError("R2 与预期的 13 字节改动不一致")
        print("PASS  原厂 → R2，65,536 字节，13 字节差异，单扇区 0xA400–0xA7FF")
        print("R2 SHA-256", R2_SHA)
        if args.readback:
            if checked(args.readback, R2_SHA) != image:
                raise ValueError("实机读回内容不一致")
            print("PASS  断电后读回文件与 R2 逐字节相同")
        if args.sector:
            with args.sector.open("xb") as file:
                file.write(image[START:END])
            print(f"已生成 1,024 字节扇区文件 {args.sector}，未操作设备")
    except (OSError, ValueError) as err:
        parser.error(str(err))


if __name__ == "__main__":
    main()
