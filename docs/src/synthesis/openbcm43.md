# OpenBCM43: Wi-Fi

## What you will learn

- Which Wi-Fi chip the iMac G5 has, what Leopard runs on it, and why none of that can be on the image.
- How OpenBCM43, the project's own driver, reaches the chip, loads an open firmware into it, and stays within its limits when it transmits.
- How it joins a WPA2 network by itself: the scan, the association, the four-way handshake and the encryption of each frame.
- What the `wifi` command does, how a network is joined at boot, and where the keys are kept.
- Where each piece of knowledge came from and under which licence, what the tests on the iMac showed, and what was not tested.

## Words used here

Wi-Fi is the trade name of IEEE 802.11, the standard for wireless local networks. A station, here the Mac, joins an access point, which announces its network by a name, the SSID, in short frames called beacons. A chip whose own processor runs only the timing-critical part of the protocol, such as acknowledging a frame, and leaves scanning, joining and keys to the host is called SoftMAC. The program on that processor is the chip's firmware, which the host's driver loads at every power-up. CCK and OFDM are the two modulations of 802.11g: CCK carries 1 to 11 Mbit/s, OFDM 6 to 54 Mbit/s. WPA2 with a pre-shared key (PSK) protects a network: a passphrase gives the key, a four-way handshake between the station and the access point derives the session's keys from it, and CCMP, built on AES, encrypts each frame. The part of the station that runs the handshake is the supplicant.

## Why a new driver

The iMac G5 (`PowerMac12,1`) has AirPort Extreme, a Broadcom BCM4318 (`pci14e4,4318`) on the K2's PCI bus, an 802.11b/g chip of the 2.4 GHz band. Leopard drives it with `IO80211Family` and its plug-in `AppleAirPortBrcm4311`, joins networks through the private Apple80211 framework and its daemons, and loads Broadcom's own firmware into the chip. All of it is closed, as [What stays closed](what-stays-closed.md) lists; [Wi-Fi](wifi.md) looks at each part, and at the open code there is for the chip. Rule 5 keeps it off the image ([The rules](../method/rules.md)).

The image needs three things in its place: a driver, a supplicant, and firmware for the chip's own processor. The first two are the project's own code. The third is OpenFWWF, the open firmware of the University of Brescia. The image's network path is the one [Step 3](../steps/step-3-network-and-ssh.md) built for Ethernet: OpenBCM43 hands the kernel Ethernet frames, so the kernel, `ifconfig`, configd and the DHCP client see `en1` as one more Ethernet interface.

| File | What it holds |
|---|---|
| [OpenBCM43.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/OpenBCM43.cpp), [Command.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Command.cpp) | `start` and `stop`, the interface, the commands that `wifi` sends |
| [Backplane.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Backplane.cpp) | the chip's cores and the window through which they are reached, and the SPROM |
| [Firmware.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Firmware.cpp), [MAC.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/MAC.cpp), [Interrupt.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Interrupt.cpp), [PHY.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/PHY.cpp), [Calibration.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Calibration.cpp) | the firmware, the initial register values, the radio, the interrupts, the first burst |
| [Receive.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Receive.cpp), [Transmit.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Transmit.cpp), [Power.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Power.cpp), [Teardown.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Teardown.cpp) | the DMA rings, the frames sent and received, the power limit, and switching the chip off |
| [Scan.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Scan.cpp), [Station.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Station.cpp), [Supplicant.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Supplicant.cpp), [Data.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Data.cpp) | the station: scan, join, handshake, data frames |
| [Crypto.c](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Crypto.c) | AES, SHA-1, PBKDF2, key unwrapping and CCM, the same source for the driver and for `wifi` |
| [Report.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/Report.cpp) | the counters and the list of networks that `wifi` reads |
| [wifi.c](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/wifi.c), [io.github.nyg.wifi.plist](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/io.github.nyg.wifi.plist) | the command, and the launchd job that runs it at boot |
| [test/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/test/) | the tests of the cryptography, the station, the interrupts and rings, and the switching off, which need no chip |

OpenBCM43 is recorded as [D129](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d129), its firmware as [D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130). Both are `closed-replacement` rows.

## Reaching the chip

The chip is several cores on one internal bus, the backplane: a core for the chip's clocks and its SPROM, the 802.11 core, a PCI core and an internal memory. A driver reaches one core at a time, through a window that it moves by writing a PCI configuration register. The SPROM is a small memory that holds the board's MAC address, its calibration values and its power limit.

OpenBCM43 matches an `IOPCIDevice` with the name `pci14e4,4318`. Its `start` reads the PCI identity and checks that the chip is in its running power state, maps the register window, turns the crystal on if it is off, lists the cores, and reads the SPROM, whose checksum must be right. Then it publishes the interface. It goes no further unless the chip is a BCM4318 whose second core is the 802.11 core and the SPROM is of revision 2. Later, before it loads the firmware, it also insists that the radio and PHY versions are the ones it knows: PHY version `0x3207` and radio `0x8205017f`. On anything else it logs the value and stops.

Nothing is transmitted by this, and the 802.11 core is not even started: it waits for the firmware and for the interface to be brought up. When the driver stops, it writes the PCI configuration back as it found it.

The frames move through two DMA rings. The memory of a ring is one contiguous block that IOKit maps for the chip through the iMac's DART, the part of the U4 that gives devices their own view of memory ([PowerPC Macs](../background/powerpc-macs.md)). The receive ring has 32 buffers of 4,096 bytes, the transmit ring 32 frames. The driver always keeps one receive buffer back: the chip says only which buffer it will fill next, so a ring with all 32 filled would look like an empty one. The chip interrupts when a frame has come in or a frame has been sent. An error of the DMA engine switches the chip off, and so do 1,000 interrupts with no cause of its own, which the driver counts anew every 15 seconds while it is joined.

To switch it off, the driver stops both DMA engines, puts the 802.11 core in reset, clears the chip's right to start transfers on the PCI bus, and only then gives the memory back. If neither the engines nor the core can be shown to have stopped, it keeps the memory, leaves that right cleared and does not start the chip again until the kext is loaded anew, so the chip can never write into memory that something else has got.

## The firmware

The chip has no firmware of its own in flash, and Broadcom's is closed. OpenFWWF 5.2, of 2009, is the one open firmware for it, under the GPL-2.0: three files, the microcode (`ucode5`) and two lists of initial register values (`b0g0initvals5` and `b0g0bsinitvals5`), as assembly source. It comes from outside Apple's release, from the University of Brescia ([RESOURCES.md](https://github.com/nyg/PowerDarwin/blob/master/RESOURCES.md)), so it is listed apart from the 9L30 projects, in [D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130), with its hash in [manifest/9L30.sha256](https://github.com/nyg/PowerDarwin/blob/master/manifest/9L30.sha256).

Its Debian notes say it was tested on 802.11 cores of revision 5, and warn that on others the radio's behaviour is unvalidated and could damage the hardware or break the spectrum rules. The iMac's core is of revision 9. What limits the driver keeps to is [below](#the-limits-on-transmitting).

[scripts/assemble-openfwwf](https://github.com/nyg/PowerDarwin/blob/master/scripts/assemble-openfwwf) makes the files in the build. Assembling takes `b43-asm`, of b43-tools, under the GPL-2.0, which takes flex and bison: the script builds flex 20.3 and bison 13 of the 9L30 list, with Apple's patches, with the release's own `gcc` 4.0, then `b43-asm`, then the firmware, and compares the three files with the hashes in [manifest/openfwwf.sha256](https://github.com/nyg/PowerDarwin/blob/master/manifest/openfwwf.sha256). Flex and bison are used only to build the assembler and reach no image. The build order's last step puts the files in a Root of their own, which `make-test-image` copies to `/usr/share/firmware/openfwwf`. The files run on the chip's processor, not on the Mac's.

`wifi` hands the files to the driver as one command. The driver keeps them only if each has the form of its kind, to the last byte, and takes others in their place only while the chip is off. At every start of the chip it resets the 802.11 core, loads the microcode, waits for it to say it has started, and reads the version. OpenFWWF reports itself as revision 410 with the date `0xffff`, which marks an open firmware, and the driver logs it:

```
OpenBCM43: microcode revision 410, patch 2160, date 0xffff, time 0x7c0a, capabilities 0x0000, open
```

OpenFWWF has no hardware encryption, so the driver encrypts and decrypts every frame in software.

## The limits on transmitting

A radio can exceed the limits of the board, or of the country, if a driver asks it to. OpenBCM43 is written so that it asks for as little as it can, and stops when it cannot tell what it asks for.

- It transmits only on channels 1 to 11, and only on the channel of the network that it is joining or has joined. Every frame passes one check, `mayTransmit`, before it goes to the chip; the burst before the join checks the channel itself.
- It scans passively: it listens for beacons on channels 1 to 11, 130 ms each, and sends no probe request.
- The transmit power is fixed at the strongest attenuation the driver can set, baseband 11 and radio 15, from the moment the radio is set up, before the chip may receive. The local-oscillator calibration, which the chip's other drivers run to use more power and a cleaner signal, is not done.
- The limit is the lowest of 10 dBm, the SPROM's maximum (18 dBm on this board) and the lowest limit the network's beacon announces for the channel in its country. A network whose beacon gives a negative limit is not joined.
- Before the first frame, one burst of the dummy transmission that FreeBSD's bwn uses is sent on the channel, and the chip's power detector is read. The value must be within 10 of the idle value in the SPROM, or there is no transmission.
- After each frame it has sent, the driver reads the detector and turns the value into decibels with the SPROM's power table. Above the limit, it stops the MAC, or halts the microcode if the MAC does not say that it has stopped, and switches the chip off at the end of the same interrupt. Nothing more is transmitted until the next `wifi join` or `wifi start`.

The chip acknowledges each frame it receives by itself, in the modulation in which the frame came. The association request offers the OFDM rates, so access points send data to the driver at up to 54 Mbit/s, and the chip then acknowledges in OFDM. The driver counts the frames that the chip answers and reads the detector on every fourth one, against the same limit. If 32 frames of one modulation, sent or answered, pass without a reading of it, the driver switches the chip off in the same way.

The microcode answers any frame that is sent to the address in the chip's filter, whether the station has joined a network or not (`send_response` in `ucode5.asm`). Until a network is chosen, the driver keeps an address there that it draws at random at each start of the chip and that nobody else knows, so a scan brings no answer out of it.

The power the driver reports is the value the SPROM's table gives for the detector's reading. It is an estimate. At this attenuation the detector mostly reads its idle level, so the estimate does not say how far below the limit the power is, only that the reading is no higher. No instrument measured it.

The driver sends at 1, 2, 5.5 and 11 Mbit/s, with CCK, and steps up after 12 frames acknowledged at their first try, and down after 3 that were not. It never sends a frame of its own in OFDM.

## Joining a network

The station is a state machine. Timeouts and refusals lead back to `waiting` when the network is to be joined again, and to `idle` when it is not:

```mermaid
stateDiagram-v2
    [*] --> idle
    idle --> scanning: join
    waiting --> scanning: after 2 s, doubling to 60 s
    scanning --> authenticating: network found
    authenticating --> associating
    associating --> handshake
    handshake --> joined: keys installed
    joined --> waiting: lost
    scanning --> waiting: not found
    scanning --> idle: not found, join not kept
    joined --> idle: leave
```

The driver joins a network only if its beacon says WPA2 with a pre-shared key and CCMP for both pairwise and group traffic, on a channel from 1 to 11 that the country its beacon names, if it names one, allows. When several access points carry the name, it takes the strongest. During the scan it keeps only the beacons that carry the name, so that a crowd of other networks cannot fill its list of 64. It sends an open-system authentication and an association request, up to four times each, 300 ms apart, and gives up after that.

The handshake is the supplicant's. Message 1 carries the access point's nonce; the driver draws its own from the kernel's random source, derives the session keys with the PRF of 802.11 from the pre-shared key, both nonces and both MAC addresses, and answers with message 2, signed with HMAC-SHA1. Message 3 must carry a valid signature, a replay counter greater than any before, the same nonce, and the network's own RSN element, compared with the one in the beacon, so that an attacker in the middle cannot have changed the security settings. It also carries the group key, unwrapped with AES key wrap, whose index must be 1, 2 or 3. The driver answers with message 4 and installs the keys. Signatures and keys are compared in constant time. After that the driver drops any plaintext frame that is not a key frame, and a new group key is accepted only in an encrypted frame with a valid signature. An access point that starts a new handshake on an installed pairwise key makes the driver leave and join again: it never reinstalls the key.

Once the keys are in, the driver reports the link as up, and configd starts DHCP on `en1`, as on any Ethernet interface. A data frame goes from Ethernet to 802.11 and back with the 802.2 SNAP header that carries its type. CCMP is AES in CCM mode: the driver encrypts outgoing frames with a packet number that grows with each one, and drops any incoming frame whose number is not greater than the last, counting whether it was a duplicate, a retransmission or a frame out of order. It does not put fragments together, and drops every frame that is one.

While it is joined, the driver checks once a second that the network's beacons still come. After 6 seconds without one, it takes the network as lost and, when the settings file asked for it or a join was once completed, waits and joins again, first after 2 seconds and then after twice as long each time, up to 60 seconds, until `wifi leave`. Switching the interface off and on joins again in the same way.

## The `wifi` command

`/usr/sbin/wifi` drives it, through the IORegistry. The driver takes commands from root only; the status is for anyone to read:

| Command | What it does |
|---|---|
| `wifi scan` | lists the networks heard, with channel, signal and kind of security; a byte of a name that is not printable ASCII, or is a backslash, is shown as `\x` and its value |
| `wifi join [network]` | asks for the passphrase and joins |
| `wifi status [-v]` | prints the state, the signal, the rate and the power estimate; `-v` adds the counters |
| `wifi leave` | leaves the network and forgets its key |
| `wifi save [network]` | asks for the passphrase and writes `/etc/wifi.conf` |
| `wifi start` | joins the network of `/etc/wifi.conf` and keeps trying |
| `wifi firmware` | loads the firmware, which the other commands do by themselves when it is not loaded |

A passphrase is typed at a terminal, never given on the command line or through a pipe, and `wifi` turns it into the 256-bit key itself: PBKDF2 with HMAC-SHA1, 4,096 rounds, salted with the network's name. A 64-digit hexadecimal key is taken as it is. Only the key, not the passphrase, reaches the driver and the settings file, and the driver refuses a join without it.

`/etc/wifi.conf` holds two lines, `network` and `key`. The key of a network is as good as its passphrase for joining it. `wifi start` refuses the file unless it belongs to root and nobody else can read or write it, and `wifi save` creates it that way. The file is written under another name and renamed over the old one, so it is never half written.

At boot, launchd runs `wifi start` (`io.github.nyg.wifi.plist`). Without `/etc/wifi.conf` it does nothing. With it, it waits up to 60 seconds for the driver, loads the firmware, brings the interface up and joins. Nothing on the image scans or transmits on its own when that file is absent.

OpenBCM43 is not in the driver cache (`Extensions.mkext`): kextd loads it once the root volume is mounted, so nothing of it runs earlier in the boot.

## The kext and the build

`replacements/OpenBCM43/` holds the kext, the command and the launchd job, built together by one Makefile that darwinbuild runs with the compiler of [rule 4](../method/rules.md). [manifest/plists/9A581.plist](https://github.com/nyg/PowerDarwin/blob/master/manifest/plists/9A581.plist) gives it the headers of IONetworkingFamily, IOPCIFamily and xnu, and the kext links against the KPIs of Leopard's kernel and IONetworkingFamily. Apple's private headers of IONetworkingFamily name the network buffer by its old type or its new one, as `__MBUF_TRANSITION_` is defined or not: the Makefile defines it, as AppleGMACEthernet's `UniNEnet.h` does ([Step 15](../steps/step-15-wifi.md#the-network-buffer-has-two-types)).

The tests in `test/` build the cryptography, and the station with a mock chip under it, as ordinary programs, which need no header of Apple's. The cryptography's 98 checks are mostly published vectors: AES from FIPS-197, SHA-1 from RFC 3174, HMAC from RFC 2202, key wrap from RFC 3394, PBKDF2 from RFC 6070, the keys and the pseudo-random function from the 802.11 standard, and the twelve CCM vectors of RFC 3610 with an eight-byte MIC. The station's 307 checks run the scan, the four-way handshake and each refusal, the reconnection, the power limits, the data path, the commands and the firmware's files. Another 53 run the interrupts, the receive ring and the stops of transmission against a mock chip, and 29 the order in which the chip is switched off, with engines that stop and that do not. The address and undefined-behaviour sanitisers are on, and any report of theirs fails the run. They test nothing of the chip.

## Licences and where the knowledge came from

OpenBCM43 is the project's own code under the MIT licence, with parts that follow FreeBSD's drivers for the same chips. Its [LICENSE](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/LICENSE) names which files follow which:

- The backplane, SPROM, core reset and PCI core follow `sys/dev/bhnd` (siba, bhndb and their NVRAM code), BSD-2-Clause and ISC.
- The PHY, radio, MAC, DMA and power code follow `sys/dev/bwn`, BSD-2-Clause.
- Linux's b43 and ssb, under the GPL, were read for single facts only, and no code comes from them.
- The station, the supplicant, the cryptography, the reports and `wifi` are the project's own, written to the 802.11 standard and the published vectors.
- The firmware is OpenFWWF's under the GPL-2.0, and its source is in the release's source archive with the assembler's, as the licence asks ([Making the image](../method/making-the-image.md#what-the-licences-ask)).

## What the tests showed

[Step 15](../steps/step-15-wifi.md#how-it-was-proved) gives the tests and their results: the build, the tests that need no chip, QEMU, and the iMac, where the driver joined a WPA2 network by itself at every boot, held it for 70 minutes, and joined again when the access point's network was switched off and on.

## What is not done, and not tested

- The loss of the network by missing beacons is tested in the station's program and not on PowerDarwin; a network that the access point ends, and that comes back, is.
- The decryption of a group frame with a changed group key, and more than about 75 minutes of use in one run, are not tested.
- The power limit's reaction to a real rise in power cannot be tested without exceeding it.
- WPA2 only, with CCMP for pairwise and group keys: no WPA, WPA3, TKIP, WEP, open or hidden networks, and no 802.1X.
- No reassembly: a frame that comes in fragments is dropped.
- No roaming between access points of one network: after a loss, the driver scans again and takes the strongest.
- No power save, no 802.11n, no second band, no access point or ad hoc mode.
- No encryption by the chip, since OpenFWWF has none.
- No setting of the country: the driver keeps to the network's own announcement, and to 1 to 11 without one.
- The DHCP client does not read the network's name, since bootp is built without its Wi-Fi part ([D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69)).
- No Wi-Fi chip other than the BCM4318, though others with the same 802.11 core could follow.

## Where to look

- [replacements/OpenBCM43/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/), above by file, with its [LICENSE](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/LICENSE) and `test/run.sh`, which builds and runs the tests.
- [D129](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d129), [D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130) and [D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69) in DEVIATIONS.md.
- [scripts/assemble-openfwwf](https://github.com/nyg/PowerDarwin/blob/master/scripts/assemble-openfwwf), [manifest/openfwwf.sha256](https://github.com/nyg/PowerDarwin/blob/master/manifest/openfwwf.sha256), and the `openfwwf` and `firmware` steps of [manifest/build-order](https://github.com/nyg/PowerDarwin/blob/master/manifest/build-order).
- [hardware/powermac12-1.md](https://github.com/nyg/PowerDarwin/blob/master/hardware/powermac12-1.md) and [RESOURCES.md](https://github.com/nyg/PowerDarwin/blob/master/RESOURCES.md): the iMac's chip, and the other projects' code and papers.
- In IONetworkingFamily-47.3: `IONetworkController.cpp`, `IOEthernetController.cpp` and `IOGatedOutputQueue.cpp`. In configd-212.2: `Plugins/KernelEventMonitor/eventmon.c`, which carries the link's state to the DHCP client.
- [Step 3, part 2](../steps/step-3-network-and-ssh.md), for the network path the driver joins, and [What stays closed](what-stays-closed.md), for what remains closed.
