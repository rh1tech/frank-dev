#!/bin/bash
# tools/gcc295/build.sh: gcc 2.95.3's C compiler proper (cc1, target thumb-coff:
# Thumb-1 code) as a frank-dev program, build-gcc295/cc1.elf. The sources are
# third_party/gcc-2.95.3, unchanged; what frank-dev's C library lacks is here.
# SPDX-License-Identifier: GPL-2.0-or-later (as gcc)
set -e
H=$(cd "$(dirname "$0")" && pwd)
R=$(cd "$H/../.." && pwd)
T=$R/third_party/gcc-2.95.3
O=$R/build-gcc295; mkdir -p $O/obj
CF="-mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -ffreestanding -nostdinc -isystem $R/src/cc/include
 -fno-common -fno-pic -fno-short-enums -fno-unwind-tables -fno-asynchronous-unwind-tables -D__FRANKDEV__ -D__RP2350__
 -O2 -w -std=gnu89 -MMD -DIN_GCC -DCROSS_COMPILE -DHAVE_CONFIG_H -I$H/inc -include $H/inc/frank_cc1.h
 -I$T/build -I$T/gcc -I$T/gcc/config -I$T/include"
OBJS="toplev version tree print-tree stor-layout fold-const function stmt except expr calls expmed explow optabs
 intl varasm rtl print-rtl rtlanal emit-rtl genrtl real dbxout sdbout dwarfout dwarf2out xcoffout bitmap alias gcse
 integrate jump cse loop unroll flow stupid combine varray regclass regmove local-alloc global reload reload1 caller-save
 insn-peep reorg sched final recog reg-stack insn-opinit insn-recog insn-extract insn-output insn-emit lcm
 profile insn-attrtab thumb getpwd convert mbchar dyn-string splay-tree graph sbitmap resource hash
 c-parse c-lang c-lex c-pragma c-decl c-typeck c-convert c-aux-info c-common c-iterate obstack setjmp frank_libc"
list=""
for b in $OBJS; do
    f=$H/$b.c; [ -f $f ] || f=$H/$b.S; [ -f $f ] || f=$T/build/$b.c; [ -f $f ] || f=$T/gcc/$b.c
    [ -f $f ] || f=$T/gcc/config/arm/$b.c
    o=$O/obj/$b.o
    stale=0
    if [ ! -f $o ] || [ ! -f $O/obj/$b.d ]; then stale=1
    else
        for d in $(sed -e 's/^[^:]*://' -e 's/\\$//' $O/obj/$b.d); do [ $d -nt $o ] && { stale=1; break; }; done
    fi
    [ $stale = 1 ] && arm-none-eabi-gcc $CF -c $f -o $o
    list="$list $o"
done
$R/tools/fkcc -o $O/cc1.elf $list
