"""Center the bundled 720x1280 logo backgrounds on a 720x1612 screen."""

import struct
import sys
from pathlib import Path


def prepare_bitmap(source, destination):
    bitmap = bytearray(source.read_bytes())
    if len(bitmap) < 54 or bitmap[:2] != b"BM":
        raise ValueError(f"{source}: invalid BMP header")

    pixel_offset, header_size = struct.unpack_from("<II", bitmap, 10)
    width, height, planes, bits, compression = struct.unpack_from("<iiHHI", bitmap, 18)
    if (width, height) != (720, 1280):
        # The digits, percentage sign and animation tiles keep their size.
        destination.write_bytes(bitmap)
        return

    if header_size != 40 or planes != 1 or bits not in (24, 32) or compression != 0:
        raise ValueError(f"{source}: expected an uncompressed 24-bit or 32-bit BMP")

    stride = ((width * bits + 31) // 32) * 4
    pixel_end = pixel_offset + stride * height
    if not 54 <= pixel_offset <= pixel_end <= len(bitmap):
        raise ValueError(f"{source}: truncated BMP pixel data")

    target_height = 1612
    padding = bytes(stride * ((target_height - height) // 2))
    output = bitmap[:pixel_offset] + padding + bitmap[pixel_offset:pixel_end] + padding
    struct.pack_into("<I", output, 2, len(output))
    struct.pack_into("<i", output, 22, target_height)
    struct.pack_into("<I", output, 34, stride * target_height)
    destination.write_bytes(output)


if __name__ == "__main__":
    prepare_bitmap(Path(sys.argv[1]), Path(sys.argv[2]))
