#!/bin/sh
set -e
cd "$(dirname "$0")/.."
work=$(mktemp -d /tmp/openbcm43-test.XXXXXX)
trap 'rm -rf "$work"' EXIT
check=$1
[ -n "$check" ] || check="-fsanitize=address,undefined -fno-sanitize-recover=all"
[ "$check" != none ] || check=
include=$PWD/test/include
cc -O2 -g -std=gnu99 -Wall -Wextra $check -I. -o "$work/crypto" Crypto.c test/CryptoTest.c
"$work/crypto"
cc -O1 -g $check -c -o "$work/Crypto.o" Crypto.c
mkdir "$work/station" "$work/chip" "$work/teardown" "$work/lo"
cp Supplicant.cpp Data.cpp Station.cpp Scan.cpp Power.cpp Command.cpp Firmware.cpp PHY.h Station.h Supplicant.h Transmit.h MAC.h DMA.h Crypto.h test/HostTest.cpp "$work/station"
sed -n '/^struct OpenBCM43Beacon/,/^};/p' OpenBCM43.h > "$work/beacon.h"
for method in forgetSession forgetKeys clearCounters waitsLong countReplay startJoin leave lose endAssociation waitToJoin monitor join parseRSN parseCountry \
   signalOf handleFrame startScan scanStep scanAction reportScan setState buildHeader chooseTarget stationStep stationAction stationFrame \
   sendKeyFrame keyFrameValid installGroupKey takeKeyData takeEAPOL resetRates rateStale learnRate learnReport fallbackStep chooseRateStep buildDataHeader sendProtected sendEAPOL takeData flushInput \
   barTransmission estimatePower takePower checkPower barUnmeasured countSent countReport countReceived clearPowerReadings resetPower restartPower holdPower adjustPower takeProperties microcodeValid walkInitialValues releaseFirmware keepFirmware; do
   grep -E "^   [A-Za-z].*[ *]$method\(" OpenBCM43.h | grep -v "^   virtual"
done > "$work/methods.h"
echo "   UInt32 outputPacket(mbuf_t packet, void *param);" >> "$work/methods.h"
sed -e "/@BEACON@/{
r $work/beacon.h
d
}" -e "/@METHODS@/{
s/@METHODS@//
r $work/methods.h
}" test/OpenBCM43.h > "$work/station/OpenBCM43.h"
(cd "$work/station" && c++ -O1 -g -Wall -Wno-unused $check -I"$include" -I. -o ../host Supplicant.cpp Data.cpp Station.cpp Scan.cpp Power.cpp Command.cpp Firmware.cpp HostTest.cpp ../Crypto.o)
"$work/host"
cp Interrupt.cpp Receive.cpp Transmit.cpp Power.cpp Backplane.h MAC.h DMA.h PHY.h Transmit.h Station.h test/ChipTest.cpp test/chip/OpenBCM43.h "$work/chip"
(cd "$work/chip" && c++ -O1 -g -Wall -Wno-unused $check -I"$include" -I. -o ../ring Interrupt.cpp Receive.cpp Transmit.cpp Power.cpp ChipTest.cpp)
"$work/ring"
cp Teardown.cpp Backplane.h MAC.h DMA.h Transmit.h test/TeardownTest.cpp test/teardown/OpenBCM43.h "$work/teardown"
(cd "$work/teardown" && c++ -O1 -g -Wall -Wno-unused $check -I"$include" -I. -o ../stop Teardown.cpp TeardownTest.cpp)
"$work/stop"
cp Calibration.cpp MAC.h PHY.h test/LOTest.cpp "$work/lo"
sed -n -e '/^struct OpenBCM43LO {/,/^};/p' -e '/^struct OpenBCM43LOSearch {/,/^};/p' OpenBCM43.h > "$work/lo.h"
for method in writeRAM setBaseband setAttenuation setTransmitAttenuation dummyTransmission buildPowerTable calibrateTransmit idleBurst loopbackReaches \
   measureLoopbackGain measureFeed measureTransmitControl selectReceiveGain writeLO probeLO searchLO calibrateLO resetLO adjustLO refreshLO; do
   grep -E "^   [A-Za-z].*[ *]$method\(" OpenBCM43.h
done > "$work/lo-methods.h"
sed -e "/@LO@/{
r $work/lo.h
d
}" -e "/@METHODS@/{
s/@METHODS@//
r $work/lo-methods.h
}" test/lo/OpenBCM43.h > "$work/lo/OpenBCM43.h"
(cd "$work/lo" && c++ -O1 -g -Wall -Wno-unused $check -I"$include" -I. -o ../calibrate Calibration.cpp LOTest.cpp)
"$work/calibrate"
