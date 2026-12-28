# Sourced by build.sh and preview.sh: compiles LVGL and the fonts once per compiler, then only what changed.
# lvgl_build CC AR OUT_DIR FLAGS...
LVGL=${LVGL:-$HOME/mhi2/lvgl/lvgl}
lvgl_build() {
    local cc=$1 ar=$2 out=$3; shift 3; mkdir -p "$out"
    local key; key=$( { echo "$cc $*"; cat "$here/src/lv_conf.h"; git -C "$LVGL" rev-parse HEAD; } | sha256sum)
    if [ "$(cat "$out/key" 2>/dev/null)" != "$key" ]; then
        rm -rf "$out/o"; mkdir -p "$out/o"
        find "$LVGL/src" -name '*.c' | awk -v o="$out/o" '{printf "%s\n%s/%d.o\n", $0, o, NR}' |
            xargs -P "$(nproc)" -n 2 sh -c 'src=$1; obj=$2; shift 2; exec '"$cc"' '"$(printf '%q ' "$@")"' -w -c "$src" -o "$obj"' _
        rm -f "$out/liblvgl.a"; find "$out/o" -name '*.o' | xargs "$ar" rcs "$out/liblvgl.a"; echo "$key" > "$out/key"
    fi
    local fonts=$LVGL/scripts/generators/built_in_font
    python3 "$here/tools/icons.py" "$here/fonts/MaterialIcons-Regular.ttf" "$out/icons.ttf"
    "$cc" "$@" -c "$here/src/fonts.S" -Wa,-I"$out",-I"$fonts" -o "$out/fonts.o"
}
