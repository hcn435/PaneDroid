"""Independent checks for Annex B H.264 files produced by the Windows encoder probes."""

from collections import Counter
from hashlib import sha256
from pathlib import Path
import sys


class BitReader:
    def __init__(self, data):
        self.data = data
        self.position = 0

    def bit(self):
        if self.position >= len(self.data) * 8:
            raise ValueError('SPS bitstream ended unexpectedly')
        value = (self.data[self.position // 8] >> (7 - self.position % 8)) & 1
        self.position += 1
        return value

    def bits(self, count):
        value = 0
        for _ in range(count):
            value = (value << 1) | self.bit()
        return value

    def ue(self):
        zeros = 0
        while self.bit() == 0:
            zeros += 1
        return (1 << zeros) - 1 + self.bits(zeros)

    def se(self):
        value = self.ue()
        return (value + 1) // 2 if value % 2 else -(value // 2)


def skip_scaling_list(reader, size):
    last = 8
    next_value = 8
    for _ in range(size):
        if next_value != 0:
            next_value = (last + reader.se() + 256) % 256
        last = last if next_value == 0 else next_value


def parse_sps(nal):
    reader = BitReader(nal[1:])
    profile_idc = reader.bits(8)
    constraint_flags = reader.bits(8)
    level_idc = reader.bits(8)
    reader.ue()  # seq_parameter_set_id
    chroma_format = 1
    if profile_idc in (100, 110, 122, 244, 44, 83, 86, 118, 128, 138, 139, 134, 135):
        chroma_format = reader.ue()
        if chroma_format == 3:
            reader.bit()
        reader.ue()
        reader.ue()
        reader.bit()
        if reader.bit():
            for index in range(8 if chroma_format != 3 else 12):
                if reader.bit():
                    skip_scaling_list(reader, 16 if index < 6 else 64)
    reader.ue()  # log2_max_frame_num_minus4
    pic_order_cnt_type = reader.ue()
    if pic_order_cnt_type == 0:
        reader.ue()
    elif pic_order_cnt_type == 1:
        reader.bit()
        reader.se()
        reader.se()
        for _ in range(reader.ue()):
            reader.se()
    reader.ue()  # max_num_ref_frames
    reader.bit()  # gaps_in_frame_num_value_allowed_flag
    width = (reader.ue() + 1) * 16
    height = (reader.ue() + 1) * 16
    if not reader.bit():  # frame_mbs_only_flag
        height *= 2
    reader.bit()  # direct_8x8_inference_flag
    crop_left = crop_right = crop_top = crop_bottom = 0
    if reader.bit():
        crop_left, crop_right, crop_top, crop_bottom = reader.ue(), reader.ue(), reader.ue(), reader.ue()
    unit = 2 if chroma_format == 1 else 1
    if not reader.bit():
        unit *= 2
    width -= (crop_left + crop_right) * unit
    height -= (crop_top + crop_bottom) * unit
    return profile_idc, constraint_flags, level_idc, width, height


def inspect(path):
    data = path.read_bytes()
    assert data.startswith(b'\x00\x00\x00\x01'), f'{path.name} lacks Annex B framing'
    units = [unit for unit in data.split(b'\x00\x00\x00\x01')[1:] if unit]
    kinds = Counter(unit[0] & 0x1f for unit in units)
    frames = kinds[1] + kinds[5]
    assert kinds[5] >= 1 and kinds[7] >= 1 and kinds[8] >= 1, f'{path.name} lacks IDR or parameter sets'
    profile, flags, level, width, height = parse_sps(next(unit for unit in units if unit[0] & 0x1f == 7))
    return frames, kinds[5], profile, flags, level, width, height, len(data), sha256(data).hexdigest()


if __name__ == '__main__':
    for argument in sys.argv[1:]:
        path = Path(argument)
        frames, idr, profile, flags, level, width, height, size, digest = inspect(path)
        print(f'{path.name}: {width}x{height}, {frames} VCL frames, {idr} IDR, '
              f'profile={profile} flags=0x{flags:02x} level={level}, bytes={size}, sha256={digest}')
