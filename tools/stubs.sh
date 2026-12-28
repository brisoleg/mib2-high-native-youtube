# Sourced by build.sh: link-time stand-ins for the firmware's libc and libm, with the functions the real ones export
# (tools/unit-*.txt, made with symbols.py). They never go to the unit.     stubs_build OUT_DIR FLAGS...
stubs_build() {
    local out=$1 name; shift; mkdir -p "$out"
    for name in libc.so.3 libm.so.2; do
        grep -E '^([A-Za-z_][A-Za-z0-9]|_[a-z])[A-Za-z0-9_]*$' "$here/tools/unit-${name%%.*}.txt" | grep -v '^__' |
            sed 's/.*/.global &\n.type &, %function\n&:/' > "$out/stub.s"
        [ $name = libm.so.2 ] || for name2 in __get_errno_ptr _init_libc; do
            printf '.global %s\n.type %s, %%function\n%s:\n' $name2 $name2 $name2 >> "$out/stub.s"; done
        echo 'bx lr' >> "$out/stub.s"
        arm-none-eabi-gcc "$@" -shared -Wl,-soname,$name,--hash-style=sysv -o "$out/$name" "$out/stub.s"
    done
}
