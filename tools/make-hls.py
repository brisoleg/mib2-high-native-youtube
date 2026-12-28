#!/usr/bin/env python3
"""Cuts a video into playlists like YouTube's: MPEG-TS parts with the picture, AAC parts that begin with their time.

usage: make-hls.py VIDEO FOLDER ADDRESS_OF_FOLDER      writes NAME-v.m3u8 and NAME-a.m3u8, and for tests NAME-*-QUERY.m3u8
"""
import os, re, subprocess, sys
video, folder, address = sys.argv[1:]; name = os.path.splitext(os.path.basename(video))[0]
def run(*a): subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', *a], check=True)
def write(kind, parts):
    for query in ('', 'once', 'rate=300000'):
        with open(f'{folder}/{name}-{kind}{query and "-" + query.split("=")[0]}.m3u8', 'w', newline='') as f:
            f.write('#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-PLAYLIST-TYPE:VOD\n#EXT-X-TARGETDURATION:7\n')
            for file, length in parts: f.write(f'#EXTINF:{length:.6f},\n{address}/{file}{query and "?" + query}\n')
            f.write('#EXT-X-ENDLIST\n')
run('-i', video, '-an', '-c', 'copy', '-bsf:v', 'h264_mp4toannexb', '-muxdelay', '0', '-muxpreload', '0', '-f', 'segment', '-segment_time', '5', '-segment_format', 'mpegts',
    '-segment_list', f'{folder}/{name}.csv', '-segment_list_type', 'csv', f'{folder}/{name}-%03d.ts')
rows = [l.strip().split(',') for l in open(f'{folder}/{name}.csv')]
# each part begins where its first picture is due; the list of the muxer counts the first part from 0 instead
starts = [float(subprocess.run(['ffprobe', '-v', 'error', '-show_entries', 'format=start_time', '-of', 'csv=p=0', f'{folder}/{r[0]}'],
                               capture_output=True, text=True).stdout) for r in rows] + [float(rows[-1][2])]
rows = [(r[0], starts[i], starts[i + 1]) for i, r in enumerate(rows)]; begins = starts[0]
write('v', [(r[0], float(r[2]) - float(r[1])) for r in rows])
run('-i', video, '-vn', '-c', 'copy', '-f', 'adts', f'{folder}/{name}.aac'); data = open(f'{folder}/{name}.aac', 'rb').read()
frames = []; at = 0
while at + 7 <= len(data): n = (data[at + 3] & 3) << 11 | data[at + 4] << 3 | data[at + 5] >> 5; frames.append(data[at:at + n]); at += n
rate = (96000, 88200, 64000, 48000, 44100, 32000)[data[2] >> 2 & 15]; parts = []; k = 0
# the encoder's run-up: the MP4 gives it a time before 0
frames = frames[round(-min(0, float(subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'a', '-show_entries', 'packet=pts_time', '-read_intervals', '%+#1',
    '-of', 'csv=p=0', video], capture_output=True, text=True).stdout.strip(', \n'))) * rate / 1024):]
for i, r in enumerate(rows):
    end = float(r[2]) - begins; first = k; body = b''
    while k < len(frames) and (k * 1024 / rate < end - 1e-6 or i == len(rows) - 1): body += frames[k]; k += 1
    tag = b'com.apple.streaming.transportStreamTimestamp\0' + round(first * 1024 / rate * 90000).to_bytes(8, 'big')
    tag = b'PRIV' + len(tag).to_bytes(4, 'big') + b'\0\0' + tag
    open(f'{folder}/{name}-{i:03}.aac', 'wb').write(b'ID3\x03\0\0' + bytes([0, 0, len(tag) >> 7, len(tag) & 127]) + tag + body)
    parts.append((f'{name}-{i:03}.aac', float(r[2]) - float(r[1])))
write('a', parts)
