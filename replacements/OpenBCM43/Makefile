KEXT = $(DSTROOT)/System/Library/Extensions/OpenBCM43.kext
KERNEL_HEADERS = /System/Library/Frameworks/Kernel.framework
CFLAGS = -arch ppc -fno-common -nostdinc -Os -g -Wall -Werror \
	-I$(KERNEL_HEADERS)/PrivateHeaders -I$(KERNEL_HEADERS)/Headers \
	-fno-builtin -finline -fno-keep-inline-functions -force_cpusubtype_ALL -msoft-float -mlong-branch -static \
	-DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT -D__MBUF_TRANSITION_
CXXFLAGS = $(CFLAGS) -fno-rtti -fno-exceptions -fcheck-new -fapple-kext

install:
	mkdir -p $(OBJROOT) $(SYMROOT) $(KEXT)/Contents/MacOS
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/OpenBCM43.o $(SRCROOT)/OpenBCM43.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Command.o $(SRCROOT)/Command.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Firmware.o $(SRCROOT)/Firmware.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Backplane.o $(SRCROOT)/Backplane.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/MAC.o $(SRCROOT)/MAC.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Interrupt.o $(SRCROOT)/Interrupt.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Receive.o $(SRCROOT)/Receive.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Calibration.o $(SRCROOT)/Calibration.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Transmit.o $(SRCROOT)/Transmit.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Teardown.o $(SRCROOT)/Teardown.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Power.o $(SRCROOT)/Power.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Station.o $(SRCROOT)/Station.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Data.o $(SRCROOT)/Data.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Supplicant.o $(SRCROOT)/Supplicant.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Scan.o $(SRCROOT)/Scan.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/Report.o $(SRCROOT)/Report.cpp
	g++-4.0 -c $(CXXFLAGS) -o $(OBJROOT)/PHY.o $(SRCROOT)/PHY.cpp
	gcc-4.0 -c $(CFLAGS) -o $(OBJROOT)/Crypto.o $(SRCROOT)/Crypto.c
	gcc-4.0 -c $(CFLAGS) -o $(OBJROOT)/OpenBCM43_info.o $(SRCROOT)/OpenBCM43_info.c
	g++-4.0 -arch ppc -static -nostdlib -r -o $(SYMROOT)/OpenBCM43 $(OBJROOT)/OpenBCM43.o $(OBJROOT)/Command.o $(OBJROOT)/Firmware.o $(OBJROOT)/Backplane.o $(OBJROOT)/MAC.o $(OBJROOT)/Interrupt.o $(OBJROOT)/PHY.o $(OBJROOT)/Receive.o $(OBJROOT)/Scan.o $(OBJROOT)/Calibration.o $(OBJROOT)/Transmit.o $(OBJROOT)/Teardown.o $(OBJROOT)/Power.o $(OBJROOT)/Station.o $(OBJROOT)/Data.o $(OBJROOT)/Supplicant.o $(OBJROOT)/Report.o $(OBJROOT)/Crypto.o $(OBJROOT)/OpenBCM43_info.o -lkmodc++ -lkmod
	install -m 644 $(SRCROOT)/Info.plist $(KEXT)/Contents/Info.plist
	install -m 755 $(SYMROOT)/OpenBCM43 $(KEXT)/Contents/MacOS/OpenBCM43
	strip -S $(KEXT)/Contents/MacOS/OpenBCM43

	mkdir -p $(DSTROOT)/usr/sbin
	gcc-4.0 -arch ppc -Os -std=gnu99 -Wall -Werror -o $(SYMROOT)/wifi $(SRCROOT)/wifi.c $(SRCROOT)/Crypto.c -framework CoreFoundation -framework IOKit
	install -m 755 $(SYMROOT)/wifi $(DSTROOT)/usr/sbin/wifi
	strip $(DSTROOT)/usr/sbin/wifi

	mkdir -p $(DSTROOT)/System/Library/LaunchDaemons
	install -m 644 $(SRCROOT)/io.github.nyg.wifi.plist $(DSTROOT)/System/Library/LaunchDaemons/io.github.nyg.wifi.plist

installhdrs:
