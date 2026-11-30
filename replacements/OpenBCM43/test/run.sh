#!/bin/sh
set -e
cd "$(dirname "$0")/.."
work=$(mktemp -d /tmp/openbcm43-test.XXXXXX)
trap 'rm -rf "$work"' EXIT
check=$1
[ -n "$check" ] || check="-fsanitize=address,undefined"
[ "$check" != none ] || check=
cc -O2 -std=gnu99 -Wall -Wextra -I. -o "$work/crypto" Crypto.c test/CryptoTest.c
"$work/crypto"
cp Supplicant.cpp Data.cpp Station.h Supplicant.h Transmit.h Crypto.h Crypto.c test/OpenBCM43.h test/HostTest.cpp "$work"
sed -n '/^const UInt32 sRSNBytes/,/^   1, 0/p' Station.cpp > "$work/element.h"
printf '#include "OpenBCM43.h"\n#include "element.h"\n' > "$work/element.cpp"
cc -O1 -g $check -c -o "$work/Crypto.o" "$work/Crypto.c"
c++ -O1 -g -Wall -Wno-unused $check -I"$PWD/test/include" -o "$work/host" "$work/element.cpp" "$work/Supplicant.cpp" "$work/Data.cpp" "$work/HostTest.cpp" "$work/Crypto.o"
"$work/host"
