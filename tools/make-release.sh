#!/usr/bin/env bash
# Puts together what goes on the SD card.   usage: make-release.sh OUT_DIR(new)    CA=... other certificates (tests)
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); out=${1:?}; mkdir "$out"; m=$out/mibtube
mkdir -p "$m"/{videos,licenses} "$out/Custom/GreenMenu/scripts"
cp "$here"/build/{mibtube,MIBTubeMenu.jar} "$here"/unit/* "$m/"
cp "${CA:-$here/build/ca.crt}" "$m/ca.crt"
cp "$here/unit/mibtube.esd" "$out/Custom/GreenMenu/"
cp -r "$here"/card/sd/* "$out/"
cp "$here"/licenses/* "$m/licenses/"; cp "$here/hmi/LICENSE" "$m/licenses/MIBTubeMenu-GPL-3.0.txt"
python3 -I - "$m" <<'PY'
import sys, zlib
from pathlib import Path
m = Path(sys.argv[1])
for f in list(m.glob('*.sh')) + list(m.glob('*.esd')): assert b'\r' not in f.read_bytes(), f
lines = []
for name in 'mibtube start.sh guard.sh tile.png ca.crt MIBTubeMenu.jar'.split():
    d = (m / name).read_bytes()
    lines.append(f'{zlib.crc32(d):08x} {len(d)} {name}\n')
(m / 'files.txt').write_bytes(''.join(lines).encode())
PY
[ -z "${ZIP:-}" ] || {     # the archive for a car: with a test clip and the sources (GPL-3.0 for hmi/ and the scripts)
    cp "$here/build/test-clip.mp4" "$m/videos/test360.mp4"
    mkdir "$m/source"; cp -r "$here"/{src,fonts,licenses,hmi,tools,unit,card,docs} "$m/source/"
    python3 -I - "$out" "$ZIP" <<'PY'
import sys, zipfile
from pathlib import Path
root = Path(sys.argv[1])
with zipfile.ZipFile(sys.argv[2], 'w', zipfile.ZIP_DEFLATED) as z:
    for f in sorted(root.rglob('*')):
        if f.is_file(): z.write(f, f.relative_to(root).as_posix())
assert zipfile.ZipFile(sys.argv[2]).testzip() is None
PY
}
