# Wi-Fi: the chips, the closed parts and the open ones

## What you will learn

- Which Wi-Fi chip the iMac G5 has, read from the machine, and which chips the other PowerPC Macs of its time have.
- Which parts of Leopard's Wi-Fi Apple published, which are closed, and what the open projects ask of the closed ones.
- Which open drivers, firmware and 802.11 code exist for the iMac's chip, under which licences, and what joining a WPA2 network asks of them.
- How a Wi-Fi driver joins the image's network path, and how OpenBCM43's way compares with the others against the five rules.

Leopard's Wi-Fi drivers, its 802.11 framework and the daemons that join networks are closed, so rule 5 keeps them off the image ([What stays closed](what-stays-closed.md)). [OpenBCM43](openbcm43.md) takes their place on an iMac G5 (`PowerMac12,1`), and [Step 15](../steps/step-15-wifi.md) tells how that was proved. This chapter is about what stands around it: the hardware, Apple's side and the open side. Each finding says where it comes from: the iMac under Leopard, Apple's published sources, or the sources and documents of other projects.

## Words used here

Wi-Fi is the trade name of IEEE 802.11, the standard for wireless local networks. Its 802.11b and 802.11g forms, the two that the iMac's chip speaks, use the 2.4 GHz band at up to 11 and 54 Mbit/s. A station, here the Mac, joins an access point, which announces its network by a name, the SSID. A Wi-Fi chip's PHY and radio send and receive the signal; its MAC layer handles frames, acknowledgements and retries. A chip whose own processor runs only the timing-critical part of the MAC, and leaves scanning, joining and keys to the host, is called SoftMAC; the host's part is its 802.11 stack. The program on the chip's processor is its firmware, which the host's driver loads at every power-up. WPA2 protects a network with keys derived from a passphrase, the pre-shared key (PSK): a four-way handshake between the station and the access point derives the session keys, and CCMP, built on AES, encrypts each frame. WPA, its predecessor, uses TKIP, built on RC4. A supplicant is the code that runs the handshake on the station's side.

## The hardware

### The iMac's chip

The iMac has one Wi-Fi device, which Apple sells as AirPort Extreme. Read from the iMac under Leopard, in the device tree and the registry (`ioreg`, `system_profiler SPAirPortDataType`):

| | |
|---|---|
| Chip | Broadcom BCM4318, `vendor-id` `0x14e4`, `device-id` `0x4318`, `revision-id` 2 |
| Board | Apple's: `subsystem-vendor-id` `0x106b`, `subsystem-id` `0x4318`; node name `pci106b,4318`, `compatible` `pci14e4,4318` |
| Class | `0x028000`, a network controller of no listed kind |
| Bus | PCI, device 1 of the K2's second PCI bus, behind the HyperTransport bridge `pci106b,54` that also holds `mac-io` and the USB controllers; one interrupt line and one 8 KB register window |
| Built in | yes: the bridge's `built-in-names` property lists `WIRELESS` beside `MAC-IO` and `USB2` |
| Radio | 802.11b and 802.11g, 2.4 GHz only |

Leopard's driver publishes more in the `IO80211HardwareVersion` property of its interface: chip revision 2, 802.11 core revision 9, radio `0x82050000` and board revision `0xa`. An open driver reads these from the chip itself, through the backplane described below. The property's `driverrev`, `0x4aa1908`, is the driver's own version, 4.170.25.8, which System Profiler shows as the firmware's. Its `ucoderev`, by its name the microcode's revision, reads 0, so the version of the firmware that Leopard's driver loads is not known.

### Other PowerPC Macs

Leopard runs on PowerPC Macs with a G4 of 867 MHz or more, or a G5. The Macs of those years carry three kinds of Wi-Fi, by Apple's AirPort developer note, the FCC filing of Apple's card, Debian's PowerPC FAQ and the device lists of Linux's drivers ([RESOURCES.md](https://github.com/nyg/PowerDarwin/blob/master/RESOURCES.md)):

| Wi-Fi | Chip and IDs | In which Macs | Open drivers | Firmware |
|---|---|---|---|---|
| AirPort, 802.11b | Lucent's Hermes, on the `mac-io` bus | the earlier ones: by Debian's PowerPC FAQ, the G3 laptops, the titanium PowerBook G4s and the Power Macs before the FireWire 800 models, of which Leopard runs on the faster G4s only | `wi` in OpenBSD's and NetBSD's macppc kernels; Linux's `airport`, removed from Linux in 2023 | on the card; Linux's driver runs on it when it has no file to load |
| AirPort Extreme card, 802.11b/g, Mini-PCI | Broadcom BCM4306, `14e4:4320`, Apple's subsystem `106b:004e` | Macs from 2003 that take the card, fitted when built or later; its FCC filing of February 2003 holds installation guides for the iBook, the PowerBook and the iMac | b43 (or b43legacy for the earliest revisions), bwn, bwi | loaded by the driver: Broadcom's, or OpenFWWF, which lists the BCM4306 |
| AirPort Extreme built in, 802.11b/g | Broadcom BCM4318, `14e4:4318`, Apple's `106b:4318`, which b43's list calls "Airport Extreme 2" | the iMac G5 (iSight); users report it in a Mac mini G4 and a PowerBook G4 | b43, bwn, bwi | as for the BCM4306 |

Apple's AirPort developer note says that in the iMac G5 of October 2005 the module sits on the I/O controller's 33 MHz PCI bus, and in the Power Mac G5 of the same date on its internal 33 MHz PCI bus. Which Broadcom chip each 2005 model carries is not stated by Apple; the rows above give what sources state, and the model lists are not complete. b43 and bwn drive both Broadcom chips with one code base, so a driver for the BCM4318 could take the AirPort Extreme cards whose BCM4306 has an 802.11 core of revision 5 or later too; the earliest BCM4306, which Linux leaves to b43legacy, and the first AirPort card would need drivers of their own.

## Apple's side

### What Leopard runs

Under Leopard 10.5.8 on the iMac, these are the pieces of Wi-Fi, listed from the iMac's disk and its registry, with the version each carries:

| Piece | What it does | Source |
|---|---|---|
| `IO80211Family.kext` 216.1 | the 802.11 family: classes `IO80211Controller` and `IO80211Interface`, subclasses of IONetworkingFamily's `IOEthernetController` and `IOEthernetInterface` | closed |
| `AppleAirPortBrcm4311.kext` 366.91.21, a plug-in of the family | the driver of Broadcom's chips, class `AirPort_Brcm43xx`, which loads Broadcom's firmware into the chip | closed |
| `AirPortAtheros.kext` 320.16.2 and `AppleAirPort.kext`, plug-ins of the family | the drivers of Atheros chips and of the first AirPort card | closed |
| `Apple80211.framework` 528.1, private, with its `airport` tool | the programs' interface to Wi-Fi: open an interface, scan, associate, read the SSID, set keys | closed |
| `airportd`, `Apple80211Monitor.bundle` 528.1 (a configd plug-in), `AirPort Base Station Agent`, `networksetup` | join and remember networks, and the command `networksetup -setairportnetwork` | closed |
| eap8021x 49.9: `EAP8021X.framework`, `EAPOLController.bundle` with `eapolclient` | 802.1X, the authentication of enterprise networks (WPA2-Enterprise) and of some wired ones | open, in the 9L30 build list, not built here |
| bootp 170.1: `IPConfiguration.bundle` | DHCP, and on Wi-Fi it reads the network's SSID | open, built with `NO_WIRELESS` ([D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69)) |
| configd 212.2: SystemConfiguration, InterfaceNamer, PreferencesMonitor | names interfaces, keeps the network preferences, with AirPort's own keys | open, built |
| IONetworkingFamily 47.3 | the network family, Ethernet's classes | open, built |

Of the 9L30 build list's 386 projects, only eap8021x is about Wi-Fi, and of the 509 repositories of Apple's [apple-oss-distributions](https://github.com/apple-oss-distributions) on GitHub, eap8021x is the only one whose name says Wi-Fi, 802.11 or AirPort: no release publishes the family, a driver, the framework or the daemons. Checked with `grep` on [manifest/9L30.tsv](https://github.com/nyg/PowerDarwin/blob/master/manifest/9L30.tsv) and darwinbuild's build lists, and with GitHub's list of the organisation's repositories.

### The headers Apple did publish

Leopard's `Kernel.framework`, on the iMac's disk and in the 10.5 SDK, holds the family's headers in `Headers/IOKit/apple80211/`: `IO80211Controller.h`, `IO80211Interface.h`, `IO80211WorkLoop.h`, `apple80211_ioctl.h`, `apple80211_var.h` and `apple80211_wps.h`, each under the APSL 1.1. `apple80211_ioctl.h` defines the two ioctls through which user programs reach a Wi-Fi interface, `SIOCSA80211` and `SIOCGA80211`, with a request structure and 64 request types, `APPLE80211_IOC_SSID`, `APPLE80211_IOC_SCAN_REQ` and the others. The headers describe the interface, not the code: the user-space framework's own header, `Apple80211API.h`, is not among them, which is why bootp does not build as published ([D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69)).

### What the open projects ask of the closed ones

- bootp 170.1: `ipconfigd.c` reads the SSID with four calls into Apple80211 (`Apple80211Open`, `Apple80211BindToInterface`, `Apple80211Get` with `APPLE80211_IOC_SSID`, `Apple80211Close`), only when an interface reports the media type `IFM_IEEE80211` (`bootplib/interfaces.c`), and uses it only to skip the router check of a renewed address on networks listed as excluded. With `NO_WIRELESS`, bootp's own switch, the function returns no SSID, and every interface is treated as Ethernet.
- eap8021x 49.9: `eapolclient.tproj/wireless.c` includes `Apple80211API.h`, so the project does not build as published either. It scans, associates and sets keys through Apple80211, and for WPA it hands the driver only the master key (`APPLE80211_CIPHER_PMK`): the four-way handshake is not in its code. Its wired 802.1X uses no Apple80211.
- configd 212.2: `SCNetworkInterface.c` gives an Ethernet interface the type `IEEE80211`, AirPort, only when its controller's class conforms to `IO80211Controller`, `AirPortPCI` or `AirPortDriver`; any other is Ethernet. PreferencesMonitor writes a default configuration, with DHCP on every interface, only when no network preferences exist, that is, at the first boot (`Plugins/PreferencesMonitor/prefsmon.c`). The agent that offers to configure an interface that appears later, SCMonitor, is not built ([D61](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d61)).
- xnu 1228.15.4 has no 802.11 code: `bsd/net/` defines the media type `IFM_IEEE80211` and nothing else of 802.11. It exports to kexts the ciphers an 802.11 stack needs: `SHA1Init`, `SHA1Update`, `SHA1Final`, MD5 (`config/Libkern.exports`), `aes_encrypt_key128` and `aes_encrypt_cbc`, and `rc4_init` and `rc4_crypt` (`config/Unsupported.exports`), with AES built for PowerPC in `bsd/crypto/aes/ppc/`.
- IONetworkingFamily 47.3: a driver that subclasses `IOEthernetController` gets an Ethernet interface, `en1` beside the Ethernet port's `en0`; `IOEthernetInterface::performCommand` passes the ioctls it does not handle to its superclass, so a subclass can take ioctls of its own, as `IO80211Interface` does (`IOEthernetInterface.cpp`, and the published `IO80211Interface.h`).

## The open side

### Drivers for the BCM4318

Three open drivers know the chip, one of them in three systems. Each was checked in its source tree and manual page, which [RESOURCES.md](https://github.com/nyg/PowerDarwin/blob/master/RESOURCES.md) lists:

| Driver | System | Licence | The BCM4318 | Firmware it loads | State |
|---|---|---|---|---|---|
| b43, on the ssb bus driver | Linux | GPL-2.0-or-later (b43), GPL (ssb) | `b43_pci_bridge.c` matches `14e4:4318`; `main.c` takes 802.11 core revision 9, and a G-PHY only with radio 2050 | Broadcom's, or OpenFWWF (below) | in mainline, marked orphan in `MAINTAINERS`, still receiving fixes |
| bwn, on bhnd | FreeBSD | BSD-2-Clause; only its N-PHY code, which this chip does not use, is GPL, in `sys/gnu/dev/bwn` | `bwn.4` lists "Apple Airport Extreme, BCM4318, PCI" | Broadcom's 410.2160, from the port `net/bwn-firmware-kmod`, or an open one under `bwn-open_v4_` names | in the tree, built on every architecture, not in powerpc's `GENERIC` kernels |
| bwi | OpenBSD, NetBSD | BSD-3-Clause, from DragonFly | in both PCI tables and manual pages; MAC revision 9 supported | Broadcom's older "v3" firmware | in both trees; in macppc's `GENERIC` kernels |
| bwi | FreeBSD | BSD-3-Clause | `bwi.4` lists the same Apple card | Broadcom's v3 firmware, port `net/bwi-firmware-kmod` | in the tree |

The chip is SoftMAC: b43 and bwn run on their system's 802.11 stack, mac80211 in Linux and net80211 in FreeBSD, which scans, joins and handles keys, while the chip's firmware sends, acknowledges and retries frames. The chip is also several cores on one internal bus, the backplane, the Sonics Silicon Backplane that gives Linux's ssb its name: a PCI core, a common core with the chip's clocks and its SPROM, the small memory that holds the board's MAC address, calibration and limits, and the 802.11 core. A driver reaches each core through one window of the PCI register space, which it moves from core to core; Linux's ssb and FreeBSD's bhnd do that part.

Linux's b43 is known to run on this hardware: a Debian user reported in September 2024 that the Wi-Fi of an iMac G5 with a BCM4318 works once b43-fwcutter has installed Broadcom's firmware, and b43's code has big-endian paths and Apple's board quirks (`main.c`). A FreeBSD report of 2016 says an iMac G5's BCM4318 works there too, without naming the driver. b43 tests at run time whether the chip's DMA engine reaches 30 or 32 bits of address (`dma.c`, `b43_engine_type`); a Fedora report of 2009 shows an iMac G5 whose BCM4306 failed on the 30-bit limit, since fixed in Linux.

Sizes, counted with `wc -l`: b43's C files hold 15,303 lines, of which `main.c` 5,876, `phy_g.c` 3,057, `dma.c` 1,768 and `lo.c` 1,003; the ssb files a PCI card needs hold about 4,700. bwn's G-PHY path holds about 14,300 with its headers, of which `if_bwn.c` 7,744 and `if_bwn_phy_g.c` 3,622, plus bhnd's bus code, which is much larger because it serves every Broadcom chip.

### Firmware

The chip has no firmware of its own in flash or ROM: at every power-up its driver loads the 802.11 core's microcode and its initial register values. b43 and bwn load three files for core revisions 5 to 10: `ucode5`, `b0g0initvals5` and `b0g0bsinitvals5`, and `pcm5` for hardware encryption (b43 `main.c`; bwn `if_bwn.c`). There are two sources:

- Broadcom's, cut out of Broadcom's own drivers by b43-fwcutter (BSD-2-Clause): from `broadcom-wl-4.150.10.5` (firmware 410.2160), `5.10.56.27.3`, `5.100.138` and `6.30.163.46`. Debian's `firmware-b43-installer` picks 5.100.138 for a BCM4318 of revision 2, and downloads it at install time, since its package carries "sourceless proprietary firmware blobs". Linux's b43 documentation states that distributions may not redistribute the extracted firmware, and FreeBSD's ports mark both firmware ports `NO_PACKAGE`. It is closed, and Broadcom's.
- OpenFWWF, the Open FirmWare for WiFi networks, written at the University of Brescia, copyright the university, Lorenzo Nava, Francesco Gringoli and Michael Büsch, under the GPL-2.0. Its last release, 5.2 of 21 July 2009, holds the microcode and both initial-value files as assembly source (`ucode5.asm`, `initvals.asm`), and is built with `b43-asm`, the assembler of b43-tools (GPL-2.0, C with flex and bison, last changed in September 2026; its GitHub repository is archived). It has no `pcm5`. The release is kept by the Wayback Machine, with the same SHA-256 as the copies in Fedora's and OpenWrt's build files; RHEL 6 shipped it as `b43-openfwwf`, and OpenWrt still offers it. It works as a station, an access point and in ad hoc networks, for 802.11b/g, and its own pages list what it lacks: hardware encryption, QoS, RTS/CTS. It reports itself to the driver as firmware 410 with the date `0xFFFF`, which b43 and bwn both take as open firmware: they then turn hardware encryption and QoS off and encrypt in software (b43 `main.c`, bwn `if_bwn.c`).

OpenFWWF's Debian notes say it has been tested only on "core revision 5" variants of the BCM4306, BCM4311, BCM4318 and BCM4320, and warn that on other revisions the radio's behaviour is not validated and could damage the hardware or break spectrum rules. The iMac's 802.11 core is revision 9. b43 and bwn load the same `ucode5` files for revisions 5 to 10, and the assembler's `%arch 5` names that family of cores. No other source found says that OpenFWWF was tried on a revision 9 core; on the iMac's it runs ([Step 15](../steps/step-15-wifi.md)).

No other open firmware for these chips was found: Michael Büsch's earlier `b43-ucode` (GPL-2.0, last changed in 2008) is unfinished, and OpenFWWF's derivatives are research variants of it. bwi, in FreeBSD and the other BSDs, loads Broadcom's older v3 firmware, whose interface differs from the v4 one that OpenFWWF speaks, so it cannot load OpenFWWF.

### The 802.11 stack

An open driver for a SoftMAC chip needs an 802.11 stack under it, and xnu has none. Two open ones fit:

- OpenBSD's `sys/net80211`, 24,703 lines under the ISC and BSD licences. It runs WPA and WPA2 with a pre-shared key in the kernel: the four-way handshake (`ieee80211_pae_input.c`, `ieee80211_pae_output.c`), the key derivation (`ieee80211_crypto.c`), CCMP and TKIP in software, on 3,146 lines of `sys/crypto` (AES, RC4, HMAC, key wrap, Michael, MD5, SHA-1). `ifconfig` derives the key from the passphrase with PBKDF2 in user space and hands it to the kernel with `SIOCS80211WPAPSK`; a user joins with `ifconfig bwi0 join home wpakey <passphrase>`. Only WPA2-Enterprise needs a supplicant, wpa_supplicant.
- FreeBSD's `sys/net80211`, 65,020 lines under BSD licences, which leaves WPA's handshake to wpa_supplicant (BSD licence since 2012), through `src/drivers/driver_bsd.c`.

OpenBSD's stack has been ported into IOKit before. OpenIntelWireless's itlwm (GPL-2.0, for Intel chips, macOS 10.13 to 14) carries 27,592 lines of OpenBSD's net80211 and presents the card as an `IOEthernetController`, as OpenBCM43 does; its sibling AirportItlwm subclasses Apple's `IO80211Controller` instead. Voodoo80211 (BSD-2-Clause) ported the same stack onto `IO80211Controller`, built against Mac OS X 10.7's headers. Both are for Intel Macs on later systems, not for PowerPC or Leopard.

### What joining a network takes

Joining an open network takes a scan (probe requests, and the access points' beacons and probe responses), open-system authentication and association, then data frames turned to and from Ethernet frames. WPA2 with a passphrase adds:

- the PSK, by PBKDF2-HMAC-SHA1, which the image's OpenSSL already has;
- the four-way handshake, EAPOL-Key frames signed with HMAC-SHA1, whose keys come from a pseudo-random function built on HMAC-SHA1, and the group key, unwrapped with AES key wrap;
- CCMP on every data frame, AES in counter mode with a CBC-MAC.

xnu exports AES, RC4, SHA-1 and MD5 to kexts (above). OpenBCM43 carries its own AES and SHA-1 all the same, with HMAC, the key wrap and CCMP on top of them, so that one source serves the driver, the command and the tests. WPA3, whose SAE handshake replaces the PSK, is not supported: a network that accepts only WPA3 refuses a WPA2 station, and one in WPA2/WPA3 transition mode accepts it.

## Into the network stack

The image's network path from driver to address is the one [Step 3](../steps/step-3-network-and-ssh.md) built for Ethernet, and OpenBCM43 joins it at its first link:

1. The driver subclasses IONetworkingFamily's `IOEthernetController` and hands the stack Ethernet frames: it turns each outgoing frame into an 802.11 data frame, with the 802.2 header that carries the frame's type, and each incoming data frame back. The kernel, `ifconfig`, BPF and the DHCP client then see `en1` as one more Ethernet interface.
2. InterfaceNamer names it `en1`. At the first boot, PreferencesMonitor's default configuration gives it DHCP, as it gives `en0`, if the driver has published the interface before IOKit goes quiet. On an image whose preferences already exist, `en1` has no network service until something adds one, since SCMonitor is not built and `wifi` adds none: on such an image `ipconfig set en1 DHCP` asks for an address by hand, which was not tried.
3. Once the station has joined, and for WPA2 once the handshake has set the keys, the driver reports the link as up with `setLinkStatus`. IONetworkingFamily turns that into the kernel event `KEV_DL_LINK_ON`, which configd's KernelEventMonitor posts in the dynamic store, and IPConfiguration starts DHCP on `en1`. When the station leaves the network, the link goes down, and IPConfiguration drops the address.
4. bootp's `NO_WIRELESS` ([D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69)) costs nothing more: IPConfiguration treats `en1` as Ethernet, and its one use of the SSID is the list of networks on which it does not check a cached address by asking the router.
5. configd types the interface as Ethernet, not as AirPort, since the driver's class is not Apple's `IO80211Controller`; the AirPort keys of the network preferences (`kSCEntNetAirPort`, with `PreferredNetwork` and `JoinMode`) stay unused, as nothing on the image reads them.

## The ways compared

The chip needs a driver, an 802.11 stack with WPA2, a command to join networks, and firmware. The first three can be the project's own code, built with the release's compilers, which every rule allows ([The rules](../method/rules.md)). The ways differ in the firmware:

| Way | Hardware | Firmware | Against the rules |
|---|---|---|---|
| The built-in chip with OpenFWWF, as OpenBCM43 does | the iMac's own | open, GPL-2.0, assembled from its source in the build | rules 2 to 5 kept; OpenFWWF is from outside Apple's release |
| The built-in chip with Broadcom's firmware | the iMac's own | closed, and Broadcom's: no image or release may hold it, so each user would cut it from an archive they fetch | a closed binary would run on every machine that installs it, which rule 5 keeps off the image |
| A USB adapter with an Atheros AR9271 | an adapter, for any PowerPC Mac with USB 2.0 | open: `open-ath9k-htc-firmware` 1.4.0, built with a GCC for the chip's Xtensa processor | rule 5 kept; the firmware and a second compiler are from outside the release |
| Apple's own drivers and framework | the iMac's own | closed, inside Apple's driver | rule 5 |

Without any new code, an Ethernet-to-Wi-Fi bridge on the Mac's Ethernet port gives the image a wireless network with every rule kept.

The USB way would serve any PowerPC Mac and is the only one that QEMU might run, by passing an adapter through to the guest, and it would need a driver and a stack of the same size as OpenBCM43's. OpenBSD's athn(4) drives the chip and loads only that open firmware since February 2018; Linux's `ath9k_htc` loads it too. The adapter has to be found second-hand, since models change chips between versions. Nothing of it was tried.

## Where to look

- In bootp-170.1: `IPConfiguration.bproj/ipconfigd.c` (`S_copy_ssid`, `service_should_do_router_arp`), `bootplib/interfaces.c`, and `bootp.xcodeproj/project.pbxproj` for `NO_WIRELESS`. In eap8021x-49.9: `eapolclient.tproj/wireless.c`. In configd-212.2: `SystemConfiguration.fproj/SCNetworkInterface.c`, `Plugins/PreferencesMonitor/prefsmon.c`, `Plugins/KernelEventMonitor/eventmon.c`. In IONetworkingFamily-47.3: `IONetworkController.cpp` (`setLinkStatus`), `IONetworkInterface.cpp`, `IOEthernetInterface.cpp`. In xnu-1228.15.4: `config/Libkern.exports`, `config/Unsupported.exports`, `bsd/crypto/aes/ppc/`, `bsd/net/if_media.h`. In network_cmds-307.1.1: `ifconfig.tproj/`. In OpenSSL-46.11: `openssl/crypto/evp/p5_crpt2.c`.
- On Leopard: `/System/Library/Frameworks/Kernel.framework/Headers/IOKit/apple80211/`.
- [DEVIATIONS.md](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md): [D61](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d61) and [D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69); the `closed-replacement` rows of OpenSMU, OpenOnyx and OpenFWOHCI ([D81](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d81), [D94](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d94), [D119](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d119)), for how a replacement is written and credited.
- [hardware/powermac12-1.md](https://github.com/nyg/PowerDarwin/blob/master/hardware/powermac12-1.md) and [reference/imacg5/](https://github.com/nyg/PowerDarwin/blob/master/reference/imacg5/): Leopard's AirPort drivers on the iMac.
- [RESOURCES.md](https://github.com/nyg/PowerDarwin/blob/master/RESOURCES.md): b43 and ssb, bwn and bwi, OpenFWWF and b43-tools, b43-fwcutter, OpenBSD's and FreeBSD's net80211, wpa_supplicant, itlwm and Voodoo80211, athn(4) and open-ath9k-htc-firmware, Apple's AirPort developer note, the FCC filing, Debian's PowerPC FAQ, and the users' reports of Linux and FreeBSD on an iMac G5.
- [OpenBCM43](openbcm43.md), [Step 15](../steps/step-15-wifi.md), [What stays closed](what-stays-closed.md), [What's next](../steps/whats-next.md), [Step 3](../steps/step-3-network-and-ssh.md).
