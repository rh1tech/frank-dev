#!/usr/bin/env python3
"""tools/uploaddir.py: a directory tree onto the board's card, over one console
connection ("~C put~" for each file, as tools/upload.py does one).

  tools/uploaddir.py LOCAL_DIR /PATH/ON/CARD [PORT] [--skip NAME]...

--skip leaves a file or directory of that name out.
SPDX-License-Identifier: GPL-3.0-or-later"""
import glob
import os
import sys
import time

import serial


def checksum(data):
    s = 0
    for b in data:
        s = (s * 31 + b) & 0xffffffff
    return s


def put(s, remote, data):
    s.reset_input_buffer()
    s.write(('~C put %s %d~' % (remote, len(data))).encode())
    buf, t = b'', time.time() + 5
    while b'PUT READY' not in buf and b'PUT FAIL' not in buf and time.time() < t:
        buf += s.read(256)
    if b'PUT READY' not in buf:
        return 'no PUT READY'
    for i in range(0, len(data), 512):
        s.write(data[i:i + 512])
        t = time.time() + 5
        while time.time() < t:
            if s.read(1) == b'+':
                break
        else:
            return 'no answer after %d bytes' % i
    buf, t = b'', time.time() + 10
    while b'PUT OK' not in buf and b'PUT FAIL' not in buf and time.time() < t:
        buf += s.read(256)
    line = [l for l in buf.decode(errors='replace').splitlines() if 'PUT' in l]
    line = line[-1] if line else 'no answer'
    return None if 'PUT OK' in line and line.split()[-1] == '%08x' % checksum(data) else line


def main():
    args = [a for a in sys.argv[1:]]
    skip = []
    while '--skip' in args:
        i = args.index('--skip')
        skip.append(args[i + 1])
        del args[i:i + 2]
    if len(args) < 2:
        sys.exit(__doc__)
    local, remote = args[0].rstrip('/'), args[1].rstrip('/')
    port = args[2] if len(args) > 2 else sorted(glob.glob('/dev/cu.usbmodem*01'))[0]
    files = []
    for root, dirs, names in os.walk(local):
        dirs[:] = sorted(d for d in dirs if d not in skip)
        files += [os.path.join(root, n) for n in sorted(names) if n not in skip and not n.startswith('.')]
    s = serial.Serial(port, 115200, timeout=0.2)
    t0, total, bad = time.time(), 0, 0
    for n, f in enumerate(files):
        data = open(f, 'rb').read()
        dst = remote + '/' + os.path.relpath(f, local).replace(os.sep, '/')
        err = put(s, dst, data)
        total += len(data)
        if err:
            bad += 1
            print('\n%s: %s' % (dst, err))
        print('\r%d/%d files, %d KB' % (n + 1, len(files), total // 1024), end='', flush=True)
    print('\n%d files, %d KB in %.0f s, %d failed' % (len(files), total // 1024, time.time() - t0, bad))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
