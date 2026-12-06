#!/bin/bash
# tests/fkas/compare.sh FKAS FILE.s...: fkas against GNU as (arm-none-eabi-as, Thumb-1):
# the same bytes in every section and the same relocations
fk=$1; shift
T=$(mktemp -d); bad=0; n=0
for s in "$@"; do
    n=$((n+1)); b=$(basename "$s" .s)
    sed -e 's/^\t\.section \.rdata/\t.section .rodata/' "$s" > $T/$b.s
    arm-none-eabi-as -mthumb -mcpu=cortex-m0 -o $T/$b.gas.o $T/$b.s 2> $T/$b.gas.err || { echo "$b: GNU as failed"; head -3 $T/$b.gas.err; continue; }
    if ! $fk $T/$b.s $T/$b.fk.o 2> $T/$b.fk.err; then echo "$b: fkas failed"; head -5 $T/$b.fk.err; bad=$((bad+1)); continue; fi
    ok=1
    for sec in .text .data .rodata; do
        arm-none-eabi-objcopy -O binary -j $sec $T/$b.gas.o $T/g.bin 2>/dev/null; arm-none-eabi-objcopy -O binary -j $sec $T/$b.fk.o $T/f.bin 2>/dev/null
        if ! cmp -s $T/g.bin $T/f.bin; then echo "$b: $sec differs"; ok=0
            cmp $T/g.bin $T/f.bin | head -1; fi
    done
    for o in gas fk; do
        arm-none-eabi-readelf -rW $T/$b.$o.o | awk '/^[0-9a-f]+ /{print $1, $3, $5, $6}' | sort > $T/$b.$o.rel
        arm-none-eabi-nm $T/$b.$o.o | grep -v " [tTdDbBrR] \.L" | grep -v " [tdb] \$[tdab]" | sort > $T/$b.$o.sym
    done
    if ! cmp -s $T/$b.gas.rel $T/$b.fk.rel; then echo "$b: relocations differ"; diff $T/$b.gas.rel $T/$b.fk.rel | head -6; ok=0; fi
    if ! cmp -s $T/$b.gas.sym $T/$b.fk.sym; then echo "$b: symbols differ"; diff $T/$b.gas.sym $T/$b.fk.sym | head -6; ok=0; fi
    [ $ok = 1 ] || bad=$((bad+1))
done
echo "compare: $n files, $bad differ"
rm -rf $T
[ $bad = 0 ]
