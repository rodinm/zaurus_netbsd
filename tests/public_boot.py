"""Check the actual public CF FAT16 bytes and simulate the Sharp shell launcher."""
from pathlib import Path
import struct
import subprocess
import tempfile

def read_fat(image):
    # Read root short names only. All files needed for boot must be DOS 8.3.
    with image.open('rb') as stream:
        stream.seek(454)
        lba, size = struct.unpack('<II', stream.read(8))
        assert (lba, size) == (2048, 131072)
        stream.seek(lba*512)
        data = stream.read(size*512)
    assert len(data) == size*512
    bps, spc, reserved, copies, entries, _, _, sectors = struct.unpack_from('<HBHBHHBH', data, 11)
    assert bps == 512 and spc > 0 and copies > 0
    root = bps*(reserved+copies*sectors)
    first = root + ((entries*32+bps-1)//bps)*bps
    width = spc*bps
    count = (len(data)-first)//width
    assert 4085 <= count < 65525
    files = {}
    for offset in range(root, root+entries*32, 32):
        item = data[offset:offset+32]
        if item[0] == 0:
            break
        if item[0] == 229 or item[11] & 0x18:
            continue
        name = (item[:8].rstrip()+b'.'+item[8:11].rstrip()).rstrip(b'.').decode().lower()
        cluster, length = struct.unpack_from('<HI', item, 26)
        result = bytearray()
        seen = set()
        while len(result) < length:
            assert 2 <= cluster <= count+1 and cluster not in seen, name
            seen.add(cluster)
            start = first+(cluster-2)*width
            result.extend(data[start:start+width])
            cluster = struct.unpack_from('<H', data, reserved*bps+2*cluster)[0]
        assert not length or cluster >= 0xfff8, name
        assert name not in files, name
        files[name] = bytes(result[:length])
    return files

def check():
    files = read_fat(Path('images/zaurus_cf_public.img'))
    for name, path in {
        'netbsd.w33':'build/str/netbsd-ZAURUS_C860_STR_W100_W33',
        'netbsd.w21':'build/str/netbsd-ZAURUS_C860_STR_W100_W21',
        'netbsd':'build/kernels/netbsd-ZAURUS_C860',
        'zboot':'experimental/str/zboot-w33.sh',
        'go.sh':'experimental/str/go-w33.sh',
        'zboot.bak':'downloads/installation/zboot',
        'zbsdmod.o':'build/obj/sys/arch/zaurus/stand/zbsdmod/zbsdmod.o',
    }.items():
        assert files[name] == Path(path).read_bytes(), name
    # Exact newvers strings catch the default user@host:build-directory suffix.
    for name, ident in [('netbsd.w33', 'RETTYX_W33-1.0.1'),
                        ('netbsd.w21', 'ZAURUS_C860_STR_W100_W21'),
                        ('netbsd', 'ZAURUS_C860')]:
        assert f'NetBSD 10.2 ({ident})\n\x00'.encode() in files[name], name
    assert files['w33.new'] == files['w33.go'] == b'W33\n'
    assert not {'w33.try','w33.ok','w33.off','w21.off','noauto'} & files.keys()
    for grow in (False, True):
        with tempfile.TemporaryDirectory() as directory:
            cf = Path(directory)
            for name in ('w33.new','w33.go','netbsd.w21','netbsd.w33'):
                (cf/name).write_bytes(files[name])
            (cf/'zboot.bak').write_text('#!/bin/sh\ncat\n')
            script = files['zboot'].decode().replace('cf=/mnt/cf',f'cf="{cf}"').replace(
                'loader=/tmp/zboot-w33','loader="$cf/loader"')
            def boot():
                return subprocess.check_output(['sh','-c',script], stdin=subprocess.DEVNULL, timeout=15).splitlines()
            first = b'xboot path:/mnt/cf/netbsd.w33'
            fallback = b'xboot path:/mnt/cf/netbsd.w21'
            assert boot()[0] == first
            if grow:
                assert boot()[0] == first
                assert boot()[0] == fallback
            (cf/'w33.try').rename(cf/'w33.ok')
            assert boot()[0] == first and not (cf/'w33.new').exists()
            (cf/'W33.OFF').touch()
            assert boot()[0] == fallback
            (cf/'W21.OFF').touch()
            assert not boot()
    print('PASS public FAT16 kernels, loader, resize retry, confirmation, W21 and stock rescue')

if __name__ == '__main__':
    check()
