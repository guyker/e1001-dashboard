import sys
from pathlib import Path


def verify(factory, app, partitions):
    if len(factory) < 24 or factory[0] != 0xE9:
        raise ValueError("No ESP bootloader header at 0x0")
    if int.from_bytes(factory[12:14], "little") != 9 or factory[3] >> 4 != 5:
        raise ValueError("Bootloader is not configured for ESP32-S3 with 32 MB flash")
    if partitions[:2] != b"\xaa\x50" or not factory.startswith(partitions, 0x8000):
        raise ValueError("Merged image is missing the current partition table at 0x8000")
    if app[:1] != b"\xe9" or not factory.startswith(app, 0x10000):
        raise ValueError("Merged image is missing the current app at 0x10000")


if __name__ == "__main__":
    try:
        verify(*(Path(path).read_bytes() for path in sys.argv[1:]))
    except (OSError, ValueError) as error:
        sys.exit(str(error))
