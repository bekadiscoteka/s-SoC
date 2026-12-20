#!/usr/bin/env python3
"""Образ программы для SPI-флеш picoSoC (формат: doc/bootloader.md, "Boot from SPI flash").

    python3 tools/mkimg.py fw/main.bin fw/main.img          образ для make flash
    python3 tools/mkimg.py --hex fw/main.bin build/img.hex  то же, по байту на строку ($readmemh)

Заголовок 20 байт, little-endian, CRC32 как zlib.crc32:
    magic "PSOC" | load_addr | length | data_crc | header_crc (по байтам 0x00..0x0F)

--corrupt портит образ для тестов загрузчика: magic, header, size, data.
"""
import argparse
import struct
import sys
import zlib

MAGIC = b"PSOC"
LOAD_ADDR = 0x80000000
SIZE_LIMIT = 30720  # загрузчик принимает 1..SIZE_LIMIT-1, как в UART-протоколе


def image(data, corrupt=None):
    if not 0 < len(data) < SIZE_LIMIT:
        sys.exit(f"размер программы {len(data)} байт, допустимо 1..{SIZE_LIMIT - 1}")
    length = len(data)
    magic = MAGIC
    if corrupt == "size":
        length = 0x10000           # заголовок цел (CRC пересчитан), но длина недопустима
    if corrupt == "magic":
        magic = b"PSOX"
    head = magic + struct.pack("<III", LOAD_ADDR, length, zlib.crc32(data))
    head += struct.pack("<I", zlib.crc32(head))
    if corrupt == "header":
        head = head[:8] + bytes([head[8] ^ 0x01]) + head[9:]   # длина испорчена, CRC заголовка старый
    if corrupt == "data":
        data = data[:len(data) // 2] + bytes([data[len(data) // 2] ^ 0xFF]) + data[len(data) // 2 + 1:]
    return head + data


def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("bin", help="программа: сырой .bin, слинкованный на 0x80000000")
    p.add_argument("out")
    p.add_argument("--hex", action="store_true", help="писать hex по байту на строку для $readmemh")
    p.add_argument("--corrupt", choices=["magic", "header", "size", "data"])
    a = p.parse_args()

    with open(a.bin, "rb") as f:
        img = image(f.read(), a.corrupt)

    if a.hex:
        with open(a.out, "w") as f:
            f.writelines(f"{b:02x}\n" for b in img)
    else:
        with open(a.out, "wb") as f:
            f.write(img)


if __name__ == "__main__":
    main()
