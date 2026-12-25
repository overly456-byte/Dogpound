#!/bin/sh
# runs the loader logic on your PC, no console needed
set -e
T=$(mktemp -d)
mkdir -p $T/mods/files/sub $T/game
echo old > $T/game/a; echo new > $T/mods/files/a; echo add > $T/mods/files/sub/b
echo $T/game > $T/mods/target.txt
cc -Wall -DROOT="\"$T/mods\"" -DLOGS="\"$T/logs\"" -DHUNT="\"$T\"" -o $T/l main.c
echo xxModsxx > $T/game/eboot.bin; touch $T/mods/apply; $T/l; $T/l
grep -q hits=1 $T/logs/eboot_mods.txt
[ "$(cat $T/game/a)" = new ] && [ -f $T/game/sub/b ]
touch $T/mods/restore; $T/l
[ "$(cat $T/game/a)" = old ] && [ ! -e $T/game/sub/b ]
grep -q "game" $T/logs/found.txt || grep -q hits= $T/logs/found.txt
mkdir -p $T/x/PPSA35889; $T/l >/dev/null; grep -q PPSA35889 $T/logs/found.txt
echo PASS; rm -rf $T
