#!/usr/bin/env python3
"""Send small files into a running emulator through its diagnostic console.

usage: send.py [--tmp DIR] HOSTFILE GUESTPATH [HOSTFILE GUESTPATH ...]
       send.py [--tmp DIR] --run COMMAND
The guest's serial input buffer overruns easily, so every short line waits for
an answer before the next one. The firmware has no cksum, so the
result is checked by size.
"""
import os, re, sys, time, zlib

args = sys.argv[1:]
base = '/tmp'
if args[:1] == ['--tmp']:
    base, args = args[1], args[2:]
log = open(base + '/mhi2-debug-console.log', 'rb')
fd = os.open(base + '/mhi2-shell-commands', os.O_WRONLY)
count = 0


def run(line, wait=20):
    """Run one line. Its own output may be cut by other programs' messages."""
    global count
    count += 1
    tag = 'S%05d' % count
    log.seek(0, 2)
    text = ''
    # the quotes keep the echoed command line from matching the tag
    os.write(fd, f'{line};echo {tag}"_"K\n'.encode())
    start = asked = time.time()
    while time.time() - start < wait:
        time.sleep(.01)
        text += log.read().decode(errors='replace').replace('\r', '')
        if tag + '_K' in text:
            return text
        if time.time() - asked > 2:         # the answer was cut: ask again, do not repeat the line
            os.write(fd, f'echo {tag}"_"K\n'.encode())
            asked = time.time()
    sys.exit('no answer from the guest console')


if args[:1] == ['--run']:
    run(args[1])
    sys.exit()

for host, guest in zip(args[::2], args[1::2]):
    data = open(host, 'rb').read()
    mark = '%s.%08x' % (guest, zlib.crc32(data))    # left in the guest after a complete transfer
    if re.search(r'^HAVE', run(f'[ -f {mark} ]&&echo HA""VE'), re.M):
        print(guest, 'already there')
        continue
    run(f': > {guest}')
    for i in range(0, len(data), 32):
        run("print -n '%s'>>%s" % (''.join('\\0%03o' % b for b in data[i:i + 32]), guest))
    for _ in range(3):
        got = run(f'chmod 755 {guest};ls -l {guest}')
        if re.search(r'\s%d\s.*%s' % (len(data), re.escape(guest)), got):
            run(f': > {mark}')
            print(guest, len(data), 'bytes, size confirmed')
            break
    else:
        sys.exit(f'{guest}: size not confirmed (want {len(data)})\n{got[-400:]}')
