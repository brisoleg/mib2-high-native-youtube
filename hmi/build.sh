#!/usr/bin/env bash
# Builds MIBTubeMenu.jar for P4521. Based on mib2h-settings system/vw/build.sh (GPL-3.0).
# usage: build.sh LSD_JAR(converted with jxe2jar 9eeb45bb) ASM_DIR WORK_DIR(new)    JAVA_HOME may point to a JDK 8
set -euo pipefail
STOCK=${1:?}; ASM=${2:?}; W=${3:?}; H=$(cd "$(dirname "$0")" && pwd)
J=${JAVA_HOME:+$JAVA_HOME/bin/}
[ ! -e "$W" ] || { echo "use a new work folder"; exit 1; }
mkdir -p "$W"/{stock,helpers,tools,patched}
AVH=de/vw/mib/view/internal/AbstractViewHandler.class
CP="$ASM/asm-9.7.jar:$ASM/asm-tree-9.7.jar:$ASM/asm-analysis-9.7.jar"; T="$W/tools:$CP"
python3 -I -c 'import sys,zipfile; zipfile.ZipFile(sys.argv[1]).extract(sys.argv[2], sys.argv[3])' "$STOCK" "$AVH" "$W/stock"
"${J}javac" -source 8 -target 8 -g:none -nowarn -encoding UTF-8 -cp "$STOCK" -d "$W/helpers" "$H"/src/*.java
"${J}javac" -g:none -nowarn -encoding UTF-8 -cp "$CP" -d "$W/tools" "$H"/tools/*.java
"${J}java" -cp "$T" PatchMenuHook "$W/stock" "$W/helpers" "$W/patched"
"${J}java" -cp "$T" TestMenuHookPatch "$W/stock" "$W/patched"
python3 -I - "$W/patched" "$W/MIBTubeMenu.jar" <<'PY'
from pathlib import Path
import struct, sys, zipfile
root = Path(sys.argv[1])
with zipfile.ZipFile(sys.argv[2], 'x', zipfile.ZIP_DEFLATED) as z:
    z.writestr('META-INF/MANIFEST.MF', 'Manifest-Version: 1.0\nCreated-By: MIBTube\n\n')
    for path in sorted(root.rglob('*.class')):
        data = path.read_bytes()
        assert data[:4] == b'\xca\xfe\xba\xbe' and struct.unpack('>H', data[6:8])[0] == 46, path
        z.write(path, path.relative_to(root).as_posix())
PY
"${J}java" -cp "$T" RefCheck "$STOCK" "$W/MIBTubeMenu.jar"
find "$W/patched" -name '*.class' | LC_ALL=C sort | xargs "${J}java" -cp "$T" Verify "$W/patched" "$STOCK"
echo "OK $W/MIBTubeMenu.jar"
