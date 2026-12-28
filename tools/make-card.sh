#!/usr/bin/env bash
# Makes the virtual SD card (FAT32, 256 MiB) for the emulator: what tools/make-release.sh gives, plus card/*.sh.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); img=${1:-$HOME/mhi2/mibtube-card.img}
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
bash "$here/tools/make-release.sh" "$work/sd"
rm -f "$img"; truncate -s 256M "$img"
printf 'label: dos\nstart=2048, type=c\n' | sfdisk -q "$img"
mkfs.vfat -F 32 -n MIBTUBE --offset 2048 "$img" $((256*1024-1024)) >/dev/null
at="$img@@1M"
mcopy -i "$at" -s "$work"/sd/* ::/
mcopy -i "$at" "$here"/card/*.sh ::/mibtube/
mdir -i "$at" ::/mibtube
