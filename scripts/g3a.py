"""Check a CG50 package and fill in the word checksum omitted by mkg3a."""
import argparse
from pathlib import Path
import struct


def check(path, finish):
    data = bytearray(path.read_bytes())
    size = len(data)
    header = bytes(b ^ 0xff for b in data[:32])
    if size < 0x7114 or not header.startswith(b'USBPower\x2c\x00\x01\x00\x01\x00'):
        raise SystemExit('Invalid G3A header')
    if (header[14:16] != bytes([(size + 0x41) & 255, 1])
            or header[20] != ((size + 0xb8) & 255)
            or header[16:20] != size.to_bytes(4, 'big')
            or data[0x5c:0x60] != header[16:20]
            or data[0x2e:0x32] != (size - 0x7004).to_bytes(4, 'big')):
        raise SystemExit('Invalid G3A size or control bytes')

    # Check the original package before changing anything.
    total = (sum(data[:32]) + sum(data[36:-4])) & 0xffffffff
    if data[32:36] != total.to_bytes(4, 'big') or data[-4:] != data[32:36]:
        raise SystemExit('Invalid G3A checksum or footer')

    word_sum = sum(struct.unpack_from('>8H', data, 0x7100)) & 0xffff
    if header[22:24] == word_sum.to_bytes(2, 'big'):
        return
    if not finish or header[22:24] != b'\xff\xff':
        raise SystemExit('Invalid G3A word checksum')

    # Only the first 32 bytes are stored inverted.
    data[22:24] = (word_sum ^ 0xffff).to_bytes(2, 'big')
    total = (sum(data[:32]) + sum(data[36:-4])) & 0xffffffff
    data[32:36] = data[-4:] = total.to_bytes(4, 'big')
    path.write_bytes(data)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('path', type=Path)
    parser.add_argument('--finish', action='store_true', help='Complete a fresh mkg3a build')
    args = parser.parse_args()
    check(args.path, args.finish)
