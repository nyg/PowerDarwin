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
cp Supplicant.cpp Data.cpp Station.cpp Scan.cpp Power.cpp PHY.h Station.h Supplicant.h Transmit.h MAC.h DMA.h Crypto.h Crypto.c test/HostTest.cpp "$work"
sed -n '/^struct OpenBCM43Beacon/,/^};/p' OpenBCM43.h > "$work/beacon.h"
for method in forgetSession forgetKeys clearCounters waitsLong countReplay startJoin leave lose endAssociation waitToJoin monitor join parseRSN parseCountry \
   signalOf handleFrame startScan scanStep scanAction reportScan setState buildHeader chooseTarget stationStep stationAction stationFrame burst \
   sendKeyFrame keyFrameValid installGroupKey takeKeyData takeEAPOL resetRates learnRate buildDataHeader sendProtected sendEAPOL takeData flushInput barTransmission estimatePower takePower checkPower countOFDM; do
   grep -E "^   [A-Za-z].*[ *]$method\(" OpenBCM43.h | grep -v "^   virtual"
done > "$work/methods.h"
echo "   UInt32 outputPacket(mbuf_t packet, void *param);" >> "$work/methods.h"
sed -e "/@BEACON@/{
r $work/beacon.h
d
}" -e "/@METHODS@/{
s/@METHODS@//
r $work/methods.h
}" test/OpenBCM43.h > "$work/OpenBCM43.h"
cc -O1 -g $check -c -o "$work/Crypto.o" "$work/Crypto.c"
c++ -O1 -g -Wall -Wno-unused $check -I"$PWD/test/include" -I"$work" -o "$work/host" "$work/Supplicant.cpp" "$work/Data.cpp" "$work/Station.cpp" "$work/Scan.cpp" "$work/Power.cpp" "$work/HostTest.cpp" "$work/Crypto.o"
"$work/host"
mkdir -p "$work/teardown/IOKit"
: > "$work/teardown/IOKit/IOLib.h"
cp Teardown.cpp Backplane.h MAC.h DMA.h Transmit.h test/TeardownTest.cpp test/teardown/OpenBCM43.h "$work/teardown"
c++ -O1 -g -Wall -Wno-unused $check -I"$work/teardown" -o "$work/stop" "$work/teardown/Teardown.cpp" "$work/teardown/TeardownTest.cpp"
"$work/stop"
