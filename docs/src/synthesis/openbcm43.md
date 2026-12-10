# OpenBCM43: Wi-Fi

## What you will learn

- Which Wi-Fi chip an iMac G5 (`PowerMac12,1`) has, what Leopard runs on it, and why none of that can be on the image.
- How OpenBCM43, the project's own driver, reaches the chip, loads an open firmware into it, raises its transmit power in steps, and stays within its limits when it transmits.
- How it chooses the rate it sends at, from what it measures.
- How it joins a WPA2 network by itself: the scan, the association, the four-way handshake and the encryption of each frame.
- What the `wifi` command does, how a network is joined at boot, and where the keys are kept.
- How the driver and the firmware are built, where each piece of knowledge came from and under which licence, what the tests in QEMU and on the iMac showed, and what no test has covered.

## What works

On the iMac, OpenBCM43 drives the Wi-Fi chip as `en1`, and Ethernet stays `en0`. With a network saved in `/etc/wifi.conf`, the image joins it at boot by itself: a WPA2 network with a pre-shared key and CCMP, on channels 1 to 11. configd then starts DHCP on `en1`, as on any Ethernet interface. The driver holds the network, and joins it again when it is lost. `wifi` scans, joins, leaves, shows the state and saves a network; saving onto `/etc/wifi.conf` itself is untested ([What is missing](#what-is-missing)). The chip runs OpenFWWF, an open firmware assembled from source in the build.

QEMU's `mac99` has no Broadcom Wi-Fi chip: the kext loads there, and nothing attaches.

## Words used here

Wi-Fi is the trade name of IEEE 802.11, the standard for wireless local networks. A station, here the Mac, joins an access point, which announces its network by a name, the SSID, in short frames called beacons. A chip whose own processor runs only the timing-critical part of the protocol, such as acknowledging a frame, and leaves scanning, joining and keys to the host is called SoftMAC. The program on that processor is the chip's firmware, which the host's driver loads at every power-up. CCK and OFDM are the two modulations of 802.11g: CCK carries 1 to 11 Mbit/s, OFDM 6 to 54 Mbit/s. WPA2 with a pre-shared key (PSK) protects a network: a passphrase gives the key, a four-way handshake between the station and the access point derives the session's keys from it, and CCMP, built on AES, encrypts each frame. The part of the station that runs the handshake is the supplicant.

## Why a new driver

A Wi-Fi network needs more of a Mac than Ethernet does. The frames are encrypted, the station has to prove that it knows the key before it may send any, and the chip runs a program of its own.

The iMac has AirPort Extreme, a Broadcom BCM4318 (`pci14e4,4318`) on the K2's PCI bus, an 802.11b/g chip of the 2.4 GHz band. Leopard drives it with `IO80211Family` and its plug-in `AppleAirPortBrcm4311`, joins networks through the private Apple80211 framework and its daemons, and loads Broadcom's own firmware into the chip. All of it is closed, as [What stays closed](what-stays-closed.md) lists; [Wi-Fi](wifi.md) looks at each part, and at the open code there is for the chip. Rule 5 keeps it off the image ([The rules](../method/rules.md)). Nothing of it has an Apple source to build, so rule 2's last clause applies: the project writes a replacement.

The image needs three things in its place: a driver, a supplicant, and firmware for the chip's own processor. The first two are the project's own code. The third is not: it is OpenFWWF, the open firmware of the University of Brescia. The image's network path is Ethernet's ([Ethernet, DHCP and SSH](../system/network.md)): OpenBCM43 hands the kernel Ethernet frames, so the kernel, `ifconfig`, configd and the DHCP client see `en1` as one more Ethernet interface.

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
| [test/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/test/) | the tests of the cryptography, the station, the interrupts and rings, the switching off, and the start of transmission, which need no chip |

OpenBCM43 is recorded as [D129](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d129), its firmware as [D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130). Both are `closed-replacement` rows ([What differs from Apple's](#what-differs-from-apples)).

## Reaching the chip

The chip is several cores on one internal bus, the backplane: a core for the chip's clocks and its SPROM, the 802.11 core, a PCI core and an internal memory. A driver reaches one core at a time, through a window that it moves by writing a PCI configuration register. The SPROM is a small memory that holds the board's MAC address, its calibration values and its power limit.

OpenBCM43 matches an `IOPCIDevice` with the name `pci14e4,4318`. Its `start` reads the PCI identity and checks that the chip is in its running power state, maps the register window, turns the crystal on if it is off, lists the cores, and reads the SPROM, whose checksum must be right. Then it publishes the interface. It goes no further unless the chip is a BCM4318 whose second core is the 802.11 core and the SPROM is of revision 2. Later, before it loads the firmware, it also insists that the radio and PHY versions are the ones it knows: PHY version `0x3207` and radio `0x8205017f`. On anything else it logs the value and stops.

Nothing is transmitted by this, and the 802.11 core is not even started: it waits for the firmware and for the interface to be brought up. When the driver stops, it writes the PCI configuration back as it found it.

The frames move through two DMA rings. The memory of a ring is one contiguous block that IOKit maps for the chip through the iMac's DART, the part of the U4 that gives devices their own view of memory ([PowerPC Macs](../background/powerpc-macs.md)). The receive ring has 32 buffers of 4,096 bytes, the transmit ring 32 frames. The chip interrupts when a frame has come in or a frame has been sent, and reports each frame it has sent in a queue that keeps 16 reports: on the iMac's chip, a 17th report written before the driver reads them overwrites the oldest, whose frame then never ends. So the driver keeps at most 16 frames in flight, and with 16 unread no report is lost. Data from the network stops at 14, which leaves the last two for the driver's own key and management frames. The driver can be kept from reading that long: a line drawn on the text console holds interrupts off for about 24 ms, longer than 16 frames take. An error of the DMA engine switches the chip off, and so do 1,000 interrupts with no cause of its own, which the driver counts anew every 15 seconds while it is joined.

The chip says only which receive buffer it will fill next, and the driver reads up to there. So the driver always keeps one receive buffer back. A driver that offers the chip all 32, and is held up for as long as 32 frames take, lets the chip fill every one and come round to where the driver stands: the ring looks empty, and reception hangs until the station misses its beacons for 6 seconds and joins again. With one buffer kept back, a driver held up for 4 seconds goes on receiving ([On the iMac](#on-the-imac)).

To switch it off, the driver stops both DMA engines, puts the 802.11 core in reset, clears the chip's right to start transfers on the PCI bus, and only then gives the memory back. If neither the engines nor the core can be shown to have stopped, it keeps the memory, leaves that right cleared and does not start the chip again until the kext is loaded anew, so the chip can never write into memory that something else has got.

## The firmware

The chip has no firmware of its own in flash, and Broadcom's is closed. OpenFWWF 5.2, of 2009, is the one open firmware for it, under the GPL-2.0: three files, the microcode (`ucode5`) and two lists of initial register values (`b0g0initvals5` and `b0g0bsinitvals5`), as assembly source. It comes from outside Apple's release, from the University of Brescia ([RESOURCES.md](https://github.com/nyg/PowerDarwin/blob/master/RESOURCES.md)), so it is listed apart from the 9L30 projects, in [D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130), with its hash in [manifest/9L30.sha256](https://github.com/nyg/PowerDarwin/blob/master/manifest/9L30.sha256). The build assembles it ([How it is built](#how-it-is-built)). The files run on the chip's processor, not on the Mac's.

Its Debian notes say it was tested on 802.11 cores of revision 5, and warn that on others the radio's behaviour is unvalidated and could damage the hardware or break the spectrum rules. The iMac's core is of revision 9. What limits the driver keeps to is [below](#the-limits-on-transmitting).

`wifi` hands the files to the driver as one command. The driver keeps them only if each has the form of its kind, to the last byte, and takes others in their place only while the chip is off. At every start of the chip it resets the 802.11 core, loads the microcode, waits for it to say it has started, and reads the version. OpenFWWF reports itself as revision 410 with the date `0xffff`, which marks an open firmware, and the driver logs it:

```
OpenBCM43: microcode revision 410, patch 2160, date 0xffff, time 0x7c0a, capabilities 0x0000, open
```

OpenFWWF has no hardware encryption, so the driver encrypts and decrypts every frame in software.

## The limits on transmitting

A radio can exceed the limits of the board, or of the country, if a driver asks it to. OpenBCM43 is written so that it asks for as little as it can, and stops when it cannot tell what it asks for.

- It transmits only on channels 1 to 11, and only on the channel of the network that it is joining or has joined. Every frame passes one check, `mayTransmit`, before it goes to the chip; the burst before the join checks the channel itself.
- It scans passively: it listens for beacons on channels 1 to 11, 130 ms each, and sends no probe request.
- The transmit power starts at the strongest attenuation the driver can set, baseband 11 and radio 15, from the moment the radio is set up, before the chip may receive, and again at each start of the chip. From there the driver raises it in steps while its readings allow ([The transmit power](#the-transmit-power)). The local-oscillator calibration, which the chip's other drivers run at each attenuation for a cleaner signal, is not done.
- The limit is the lowest of 10 dBm, the SPROM's maximum (18 dBm on this board) and the lowest limit the network's beacon announces for the channel in its country. A network whose beacon gives a negative limit is not joined.
- Before the first frame, one burst of the dummy transmission that FreeBSD's bwn uses is sent on the channel, and the chip's power detector is read. The value must be within 10 of the idle value in the SPROM, or there is no transmission.
- After each frame it has sent, the driver reads the detector and turns the value into decibels with the SPROM's power table. Above the limit, it stops the MAC, or halts the microcode if the MAC does not say that it has stopped, and switches the chip off at the end of the same interrupt. Nothing more is transmitted until the next `wifi join` or `wifi start`.

A limit on the transmit power has to cover everything that leaves the antenna, and the chip sends some frames that the driver does not ask for one by one. It acknowledges each frame it receives by itself, in the modulation in which the frame came. The association request offers the OFDM rates, so access points send data to the driver at up to 54 Mbit/s, and the chip then acknowledges in OFDM. A check that read only the detector's CCK words would miss those. The driver counts the frames that the chip answers and reads the OFDM detector on every fourth one, against the same limit. After each frame it sends itself, it reads both detectors. The frame counts for the detector of its modulation, and, when it took more than three tries and its fallback is in the other modulation, for that detector as well. If 32 frames of one modulation, sent or answered, pass without a reading of it, the driver switches the chip off in the same way.

The microcode answers any frame that is sent to the address in the chip's filter, whether the station has joined a network or not (`send_response` in `ucode5.asm`). Until a network is chosen, the driver keeps an address there that it draws at random at each start of the chip and that nobody else knows, so a scan brings no answer out of it.

## The transmit power

The power the driver reports is the value the SPROM's table gives for the detector's reading. It is an estimate, and no instrument measured it. On the iMac the detector's idle level is 58, which the table gives as 2.5 dBm; 57 gives 3.5 dBm, 51 gives 7.75 dBm, 49 gives 9 dBm, and 47 gives 10.25 dBm, above the limit. An estimate of 2.5 dBm therefore says only that the power is no higher.

The driver lowers the attenuation one step at a time from baseband 11 and radio 15: baseband first, down to 2, then radio by one with baseband back at 5. bwn counts half a dB for a step of baseband and 2 dB for one of radio, so each step adds about half a dB; 29 steps lead to baseband 2 and radio 10, where bwn starts. The driver takes a step toward more power only after 4 new readings at the step it is on, and clears the detector's words at each step, so that the readings that decide the next one come from frames sent at it. It aims at 1 dB under the limit, 9 dBm with the limit of 10 dBm. For every step it keeps each modulation's highest estimate since the chip was started, and it steps toward more power only while those of the step in use are under 8 dBm. Near the top of the table one count of the detector is 0.5 to 0.75 dB, so a step that once read 8.5 dBm can later read 7.75 dBm; that lower reading does not take the power further. One estimate above 9 dBm takes the power back a step at once, without waiting for 4 readings, and the step that read it is not used again until the next start. Otherwise the power stays. The statistics that `wifi status -v` prints give the attenuation and, once there is one, each modulation's highest estimate since the chip was started.

Three rules keep a climb from passing the limit unseen:

- A modulation not read at the step in use counts as the lower of two figures: its highest estimate at the step where it was last read plus half a dB for each step since, and the other's estimate plus 1 dB. One not read since the start counts as the second. The climb stops where either modulation would reach 8 dBm.
- An estimate more than 2.5 dB above that modulation's last one, plus half a dB for each step between them, takes the power back to baseband 11 and radio 15 and holds it there until the next start.
- A detector that still reads its idle level where half a dB a step from the table's idle value would meet the limit, baseband 4 and radio 13 on the iMac, does the same.

The cut-off above and the rule of 32 frames hold at every step.

On the iMac, with one access point on channel 5, a test build of the driver with a floor that stopped the climb at chosen steps read these estimates:

| Baseband, radio | CCK | OFDM |
|---|---|---|
| 11, 15 | 2.5 dBm | 2.5 dBm |
| 7, 15 | 2.5 dBm | 2.5 dBm |
| 3, 15 | 3.5 dBm | 3.5 dBm |
| 3, 14 | 3.5 dBm | 3.5 dBm |
| 4, 13 | 4.25 dBm | 4.25 dBm |
| 4, 12 | 5 dBm | 5 dBm |
| 4, 11 | 6.5 dBm | 6.5 dBm |
| 4, 10 | 7.75 dBm | 7.25 dBm |
| 2, 10 | 7.75 dBm | 7.75 dBm |

From baseband 3 and radio 15 to baseband 2 and radio 10, 21 steps, the estimate rose by about 0.2 dB a step on this iMac, not the half a dB that bwn counts; the rules keep bwn's half a dB. CCK and OFDM read within 0.5 dB of each other at every stop, and the highest estimate was 8.5 dBm, of CCK at baseband 2 and radio 10.

## The rate

The driver sends data at 1, 2, 5.5 and 11 Mbit/s with CCK, and at 12, 18, 24, 36, 48 and 54 Mbit/s with OFDM where the network allows it. Each network gets its own ladder of steps when it is chosen: the four CCK rates, then the OFDM rates from 12 Mbit/s up that its beacon announces. 6 and 9 Mbit/s are left out, since they carry a frame no faster than 11 Mbit/s. The CCK steps are on every ladder, whether or not the beacon announces CCK rates. A network whose beacon asks for protection, because a station there that knows only CCK would not hear an OFDM frame, gets the CCK steps only. When its beacons start or stop asking, the ladder is made again and the rate starts again at 11 Mbit/s. The slot, the unit of the wait before each try, follows the network as well: 20 µs as the chip starts, 9 µs from the association on when the access point's answer announces the short slot, and back to 20 µs, or again to 9 µs, when its beacons stop or start announcing it, as bwn does. Both modulations go out at the same attenuation ([The limits on transmitting](#the-limits-on-transmitting)).

It chooses among the steps by what it measures. For each step it counts the tries of the frames it sent at that step and those the access point acknowledged, and over each window of 16 tries it takes the share that got through. A window that comes within 128 frames of the step's last one counts for a quarter of the estimate, and the estimate before it for three quarters; after a longer gap the window replaces the estimate, so that a step measured long ago is judged by what it does now. Each report from the chip counts for the step its frame was sent at, not for the one in use when the report comes in, since up to 32 frames are on their way. Key and management frames go at 1 Mbit/s and count for no step.

It sends at the step whose rate times its estimate is highest. The two steps next to the one in use take part, and any other step only while its estimate is less than 128 frames old, so an old estimate of a far step neither draws the rate nor keeps it away. A step not yet measured counts as getting half its tries through, and as measured at the join. A join starts at 11 Mbit/s, and the first window there decides whether the faster steps, not yet measured, are worth a try. When nothing gets through at the step in use, the driver goes one step down. When the step changes, the windows begun before the change are dropped.

The other steps are kept measured. One frame in 16 goes at a faster step, the one whose estimate is the oldest; each time a faster step's window does not beat the one in use, the faster steps are tried half as often, down to one frame in 128, and again one in 16 when the step changes. While the step in use gets under an eighth of its tries through, one frame in eight goes at a faster step, whatever the windows before showed: such a step loses most of its frames anyway, and where time on the air decides, the next faster step may be no better than the one in use while the fastest is much better. The next slower step is measured again, on one frame in four until a window is complete, once its estimate is 128 frames old and the step in use gets through a smaller share of its tries than the slower rate divided by its own, under half at 11 Mbit/s: only then could the slower step do better. Without that, an estimate taken during a spell of interference, when the slower steps got almost nothing through, would keep them out afterwards on a link where they are the better ones.

Each frame has a second step for its later tries. The chip sends the first three tries at the frame's own step and the others, up to seven, at its fallback: of the steps at or below the frame's own, the one whose estimate is the highest and less than 128 frames old, or the step in use while none is. A frame sent to measure a faster step that gets nothing through is then still delivered, and so is a long frame at a step that loses many of its tries. The report counts the first three tries for the frame's step and the rest for the fallback. Each try tells the other stations how long the acknowledgement after it will take, as long as the slowest one in its modulation: 60 µs after an OFDM try, which the access point answers at 6 Mbit/s or faster, and 314 µs after a CCK try, answered at 1 Mbit/s or faster.

A rule that steps down when tries are lost assumes that a slower rate gets through better. That holds when the access point hears the station weakly. It does not hold when a try is lost because something else is on the air during it: a frame of 1,500 bytes takes 12.6 ms at 1 Mbit/s and 1.3 ms at 11 Mbit/s, so a slower rate leaves more time for that. On the iMac, with one access point on channel 5 at about -52 dBm, a test build of the driver held each step in turn while it sent pings of four sizes to the access point, 200 of each at 50 ms:

| Step | Tries acknowledged, frames up to 200 bytes | Tries acknowledged, frames over 1,300 bytes | Pings of 56, 600, 1,200 and 1,472 bytes lost |
|---|---|---|---|
| 1 Mbit/s | 67% | 6.7% | 5%, 26%, 60%, 73% |
| 2 Mbit/s | 74% | 7.3% | 4%, 26%, 31%, 60% |
| 5.5 Mbit/s | 83% | 28% | 5%, 0%, 7%, 18% |
| 11 Mbit/s | 88% | 56% | 5%, 0%, 1%, 0% |

There, each faster step got more of its tries through, for frames of every size. A rule that stepped down after 3 frames that needed more than one try, and up after 12 that did not, stayed at 1 Mbit/s and lost most large frames.

With OFDM, on the same channel at about -56 dBm, a test build held each step from 11 to 54 Mbit/s in turn, again with 200 pings of each size at 50 ms:

| Step | Tries acknowledged, frames up to 200 bytes | Frames up to 700 bytes | Frames up to 1,300 bytes | Frames over 1,300 bytes | Pings of 56, 600, 1,200 and 1,472 bytes lost |
|---|---|---|---|---|---|
| 11 Mbit/s, CCK | 76% | 74% | 67% | 59% | 1, 0, 0 and 0 |
| 12 Mbit/s | 77% | 75% | 69% | 66% | 3, 2, 8 and 5 |
| 18 Mbit/s | 78% | 68% | 62% | 70% | 2, 2, 4 and 0 |
| 24 Mbit/s | 73% | 68% | 57% | 52% | 1, 0, 1 and 0 |
| 36 Mbit/s | 61% | 38% | 37% | 28% | 0, 12, 12 and 19 |
| 48 Mbit/s | 0% | 0% | 0% | 0% | all |
| 54 Mbit/s | 0% | 0% | 0% | 0% | all |

At baseband 11 and radio 15, OFDM gets about as many tries through as 11 Mbit/s up to 24 Mbit/s, fewer at 36 Mbit/s, and none at 48 or 54 Mbit/s, where Leopard sends. With more power, the fast steps get through. The test build of [The transmit power](#the-transmit-power) held 36, 48 and 54 Mbit/s at each of its stops, with 200 pings of 56 and 200 of 1,472 bytes at 50 ms, and counted the frames acknowledged within their three tries at the step itself:

| Baseband, radio | 36 Mbit/s | 48 Mbit/s | 54 Mbit/s |
|---|---|---|---|
| 11, 15 | 90% | 0% | 0% |
| 7, 15 | 94% | 25% | 0% |
| 3, 15 | 96% | 73% | 28% |
| 3, 14 | 99% | 91% | 71% |
| 4, 13 | 98% | 95% | 94% |
| 4, 12 | 100% | 100% | 96% |
| 4, 11 | 100% | 100% | 99% |
| 4, 10 | 100% | 100% | 100% |
| 2, 10 | 100% | 100% | 100% |

The frames that their own step did not get through went on at the fallback, which got nearly all of them through.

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

The handshake is the supplicant's. Message 1 carries the access point's nonce; the driver draws its own from the kernel's random source, derives the session keys with the PRF of 802.11 from the pre-shared key, both nonces and both MAC addresses, and answers with message 2, signed with HMAC-SHA1. An access point may repeat message 1: a repeat with the same nonce gets the same answer, since a new nonce would leave an answer still on its way no longer matching the driver's keys. Message 3 must carry a valid signature, a replay counter greater than any before, the same nonce, and the network's own RSN element, compared with the one in the beacon, so that an attacker in the middle cannot have changed the security settings. It also carries the group key, unwrapped with AES key wrap, whose index must be 1, 2 or 3. The driver answers with message 4 and installs the keys. Signatures and keys are compared in constant time. After that the driver drops any plaintext frame that is not a key frame, and a new group key is accepted only in an encrypted frame with a valid signature. An access point that starts a new handshake on an installed pairwise key makes the driver leave and join again: it never reinstalls the key.

Once the keys are in, the driver reports the link as up, and configd starts DHCP on `en1`, as on any Ethernet interface. A data frame goes from Ethernet to 802.11 and back with the 802.2 SNAP header that carries its type. CCMP is AES in CCM mode: the driver encrypts outgoing frames with a packet number that grows with each one, and drops any incoming frame whose number is not greater than the last, counting whether it was a duplicate, a retransmission or a frame out of order. It does not put fragments together, and drops every frame that is one.

While it is joined, the driver checks once a second that the network's beacons still come, and that the reports of its frames still come while it has frames in flight. After 6 seconds without a beacon, or 5 seconds with frames in flight and no report, which it counts as a transmit stall, it takes the network as lost and, when the settings file asked for it or a join was once completed, waits and joins again, first after 2 seconds and then after twice as long each time, up to 60 seconds, until `wifi leave`. Switching the interface off and on joins again in the same way.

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

## How it is built

`replacements/OpenBCM43/` holds the kext, the command and the launchd job, built together by one Makefile that darwinbuild runs with the compiler of [rule 4](../method/rules.md). [manifest/plists/9A581.plist](https://github.com/nyg/PowerDarwin/blob/master/manifest/plists/9A581.plist) gives it the headers of IONetworkingFamily, IOPCIFamily and xnu, and the kext links against the KPIs of Leopard's kernel and IONetworkingFamily. The Makefile defines `__MBUF_TRANSITION_`, so that IONetworkingFamily's private headers name the network buffer by its new type ([D129](#d129-openbcm43-in-place-of-apples-wi-fi)).

[scripts/assemble-openfwwf](https://github.com/nyg/PowerDarwin/blob/master/scripts/assemble-openfwwf) makes the firmware's three files. Assembling takes `b43-asm`, of b43-tools, under the GPL-2.0, which takes flex and bison: the script builds flex 20.3 and bison 13 of the 9L30 list, with Apple's patches, with the release's own `gcc` 4.0, then `b43-asm`, then the firmware ([D130](#d130-openfwwf-in-place-of-broadcoms-firmware)). The same `gcc` also preprocesses the firmware's source. The script compares the three files with the SHA-256 recorded in [manifest/openfwwf.sha256](https://github.com/nyg/PowerDarwin/blob/master/manifest/openfwwf.sha256), and stops if they differ. Flex and bison are used only to build the assembler and reach no image.

[manifest/build-order](https://github.com/nyg/PowerDarwin/blob/master/manifest/build-order) ends with the three lines that make the driver and the firmware. The last is a kind of step of its own, `firmware`, since darwinbuild does not run it: it puts the files in a Root of their own, which `make-test-image` copies to `/usr/share/firmware/openfwwf`.

```
stage openfwwf 5.2
build OpenBCM43 1.0
firmware openfwwf 5.2
```

## What differs from Apple's

### D129: OpenBCM43 in place of Apple's Wi-Fi

Leopard's Wi-Fi is closed: `IO80211Family`, `AppleAirPortBrcm4311`, the Apple80211 framework and the daemons that join networks. None has an Apple source to build, so rule 2's last clause applies, and [D129](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d129) is a replacement: OpenBCM43, a kext that drives the chip, with the 802.11 station and WPA2's handshakes and cipher inside it, the command `wifi`, and a launchd job that joins the saved network at boot. It hands the kernel Ethernet frames, so the rest of the network path is Ethernet's.

Its build needs one setting. Without it, darwinbuild stops in the code that takes packets from the kernel and gives them back:

```
Data.cpp:102: error: no matching function for call to 'OpenBCM43::freePacket(__mbuf*&)'
Data.cpp:209: error: cannot convert 'mbuf*' to '__mbuf*' in initialization
```

A network buffer is an mbuf. Leopard's kernel programming interface names it by an opaque type, `mbuf_t`, which is `__mbuf *`, and IONetworkingFamily 47.3's private headers still use the old `struct mbuf *` unless `__MBUF_TRANSITION_` is defined. The family's binary exports its functions with the opaque type. AppleGMACEthernet defines the macro at the top of `UniNEnet.h`, "to migrate to opaque mbufs", and OpenBCM43's Makefile defines it for the same reason.

### D130: OpenFWWF in place of Broadcom's firmware

The BCM4318 keeps no firmware of its own, and Broadcom's is closed. [D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130) puts OpenFWWF 5.2 in its place, assembled from source in the build ([The firmware](#the-firmware)).

The assembler is built with flex and bison. The 9L30 list has both, flex 20.3 and bison 13, as upstream tarballs with Apple's patches, so the script builds those rather than use the build machine's. Two things stand in the way, and the script handles both:

- flex's `all` target needs `help2man`, which Leopard does not have, for a manual page. The script builds the `flex` target alone.
- Apple's patch to bison makes it run `gm4` from the folder it was installed in. With none there, bison stops with exit code 141 and no message. The script links the build machine's `gm4` next to it.

### Licences and where the knowledge came from

OpenBCM43 is the project's own code under the MIT licence, with parts that follow FreeBSD's drivers for the same chips. Its [LICENSE](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/LICENSE) names which files follow which:

- The backplane, SPROM, core reset and PCI core follow `sys/dev/bhnd` (siba, bhndb and their NVRAM code), BSD-2-Clause and ISC.
- The PHY, radio, MAC, DMA and power code follow `sys/dev/bwn`, BSD-2-Clause.
- Linux's b43 and ssb, under the GPL, were read for single facts only, and no code comes from them.
- The station, the supplicant, the cryptography, the reports and `wifi` are the project's own, written to the 802.11 standard and the published vectors.
- The firmware is OpenFWWF's under the GPL-2.0, and its source is in the release's source archive with the assembler's, as the licence asks ([Making the image](../method/making-the-image.md#what-the-licences-ask)).

## How it is proved

### The build

OpenBCM43 builds in 14 seconds with the release's `gcc` 4.0, with no warning under `-Werror`. `check-image` found that of the image's 29,606 files only those that `make-test-image` writes, and the documents, came from outside the Roots.

### Without the chip

`replacements/OpenBCM43/test/run.sh` builds the cryptography, and the station with a mock chip under it, as ordinary programs, which need no header of Apple's. The cryptography's 98 checks are mostly published vectors: AES from FIPS-197, SHA-1 from RFC 3174, HMAC from RFC 2202, key wrap from RFC 3394, PBKDF2 from RFC 6070, the keys and the pseudo-random function from the 802.11 standard, and the twelve CCM vectors of RFC 3610 with an eight-byte MIC. The station's 466 checks run the scan, the four-way handshake and each refusal, the reconnection, the loss of the reports of sent frames, the room kept for the driver's own frames, the power limits, the power's climb over simulated detectors (one that reads half a dB a step, one like the iMac's, one that stays at its idle level, one that leaps, each modulation read alone, CCK read during the join only, one whose readings drop by a count at a step that read 8 dBm or more, one modulation read alone after the other read 8 dBm or more at the step, one that reads above 9 dBm once at a step, with the start that forgets both, and one that leaps at a step it comes back to), the data path, the rate, the slot time, the commands and the firmware's files. The rate is chosen over simulated links: one where the share of tries that get through falls with the time on the air, as measured on the iMac ([The rate](#the-rate)); one where only the slow rates get through; one where 5.5 Mbit/s does better than 11 Mbit/s, which gets a third of its tries through; one where 5.5 and 11 Mbit/s get nothing through; one good at every rate; a blackout of 300 frames, right after the join or after 500 frames on the measured link with frames over 1,300 bytes only, followed by that link; the same blackout right after the join followed by the link where only the slow rates get through, and by links where only 1 Mbit/s gets through; a lasting interference in which every step loses most of its tries and the slower steps more, with reports that come 16 frames late, against a driver held at 11 Mbit/s; and changes from one to another, among them a spell of that interference followed by a link that needs 5.5 Mbit/s. On a network that announces the OFDM rates, it is chosen over a link where the share falls with the time on the air for OFDM too, the iMac's link as measured with OFDM ([The rate](#the-rate)), one where 48 and 54 Mbit/s get nothing through, one where no OFDM frame gets through, and a blackout of 300 frames on the first, with the fallback step taking a frame's later tries; other checks build the ladder from the rates and the protection that beacons announce, basic rates among them, choose the fallback, share a report between the two steps, and take reports of frames sent before the ladder shrank. Another 89 run the interrupts, the receive ring, the reports of sent frames against a model of the chip's queue of 16 reports (drains held up for 1 to 100 frames, and 17 reports held, which lose the oldest as the chip does), a reply to a received frame while 16 frames are in flight, the header of an OFDM frame and of its fallback with their durations, the count of a fallback's tries for its own detector, and the stops of transmission against a mock chip, 29 the order in which the chip is switched off, with engines that stop and that do not, and 13 the start of transmission against a model of the chip's registers: the power's reset before the strongest attenuation is set, the burst, the refusals, and each new attenuation written with the MAC suspended. The address and undefined-behaviour sanitisers are on, and any report of theirs fails the run. The 98, 466, 89, 29 and 13 checks ran with no failure.

The same checks pass, without the sanitisers, on the build machine, a PowerPC Mac, whose processor is big-endian. They test nothing of the chip.

### In QEMU

QEMU has no Broadcom Wi-Fi chip. The image, with an earlier version of the driver, booted in `mac99` to a single-user shell and to the console's prompt in multi-user mode. `kextload` linked and loaded the kext on PowerDarwin's kernel, where nothing attached. `wifi status` and `wifi scan` said that there is no Wi-Fi interface, `wifi start` did nothing without a settings file, and `system.log` had nothing from the job or the kext.

### On the iMac

The image was installed on an internal partition with `install-image`, and the network was one with WPA2, a pre-shared key and CCMP.

The driver that darwinbuild builds from the repo was put on the installed partition in place of the image's, with one access point on channel 5 at about -53 dBm. A launchd job started each run at the join: pings of 56 bytes, five a second, until the attenuation had held for a minute; then two minutes of pings of 56 and 1,472 bytes together; then the other checks below. Two other drivers ran in the same place, for comparison: the same driver without the climb, which stays at baseband 11 and radio 15, earlier the same day, and Leopard's own driver, on the same day:

| Check | Result | At baseband 11 and radio 15 | Leopard |
|---|---|---|---|
| the attenuation | baseband 3 and radio 10 from 56 seconds after the join to the end, 8 minutes later, also when CCK read 7.75 dBm there again; estimates of 7.75 and 8.5 dBm, the highest 8.5 dBm for CCK and 7.75 dBm for OFDM | estimates of 2.5 dBm | not reported |
| the rate | read 16 times in 6 minutes after the attenuation had held: 54 Mbit/s, and 48 Mbit/s 3 times | 11 to 36 Mbit/s, mostly 24 Mbit/s, and 12 Mbit/s for 2 minutes | 24 Mbit/s, then 54 Mbit/s |
| UDP packets of 1,472 bytes to the router for 20 seconds, as fast as they go | 15,210 frames acknowledged, 85% of the tries, about 9.0 Mbit/s; 27,347 of the 27,393 data frames since the join sent in OFDM | 6,110 frames acknowledged, 67% of the tries, about 3.6 Mbit/s | not counted: its driver counts the packets it is given, 1.06 million in 20 seconds |

On the same day, the driver before it sent in OFDM stayed at 11 Mbit/s and got 3,241 frames acknowledged in the same 20 seconds, about 1.9 Mbit/s.

The pings lost are given for this driver alone. Its comparisons were measured at other hours, and what is lost are frames from the access point to the iMac, which Leopard's driver loses as well ([What is missing](#what-is-missing)):

| Pings to the access point, in the same run | Lost |
|---|---|
| 56 and 1,472 bytes together, 2,400 of each at 50 ms, after the attenuation had held | 75 and 40 |
| 56, 600, 1,200 and 1,472 bytes, 500 of each at 10 ms | 14, 14, 6 and 4 |
| the same, 200 of each at 50 ms | 4, 11, 4 and 2 |
| 1,472 bytes, 900 at 200 ms, over 3 minutes | 15 |

With the power raised, the driver sends at 54 Mbit/s and gets more frames through in the same time. Its own frames were nearly all acknowledged, 27,349 frames acknowledged for 27,393 data frames sent since the join, so the pings lost are replies that did not come back.

A test build of the driver without the climb, at baseband 11 and radio 15, which can hold a step and its fallback, held each pair while it sent 200 pings of each size at 50 ms. The power estimates stayed at 2.5 dBm for CCK and for OFDM throughout, against a limit of 10 dBm, and at most 7 frames went without a CCK reading and 3 without an OFDM one:

| Step, over its fallback | Frames | Through within three tries | Through on tries 4 to 7 | Lost |
|---|---|---|---|---|
| 54 Mbit/s over 18 Mbit/s | 810 | 0 | 804 | 6 |
| 54 Mbit/s over 11 Mbit/s, CCK | 809 | 0 | 782 | 27 |
| 12 Mbit/s over 11 Mbit/s, CCK | 810 | 793 | 17 | 0 |

The checks below ran with an earlier version of the driver, which sent in CCK only, gave every try of a frame the same rate and stepped down after 3 frames that needed more than one try ([The rate](#the-rate)). It and `wifi` as it is in the repo were put on the installed partition in place of the image's, and these ran with them:

| Check | Result |
|---|---|
| the driver | loads from kextd, attaches `en1`; Ethernet stays `en0` |
| at boot | joined by itself at each of 3 boots, 11 and 13 seconds after the kernel started at the two that were timed |
| `wifi scan` | 9 networks heard in 130 ms on each channel, with nothing transmitted; no byte outside ASCII printed |
| pings over `en1` | 48 of 50 |
| 2 downloads of 10,485,760 bytes over `en1` | 856 and 752 kB/s; 9,529 of 9,530 frames acknowledged; no transmit, receive or decryption error |
| a join without a key, or with one that is not 32 bytes of data, and an unknown command | refused, the state unchanged, nothing sent |
| firmware cut short: the microcode, and each list of values | refused; whole files are refused while the chip is on and taken while it is off, twice in a row, and the next join works |
| `wifi leave` | idle, nothing sent after it |
| `ifconfig en1 down` and `up`, 20 times, done twice | joined again every time; 64 and 73 of 100 pings sent within seconds of the join |
| the kext unloaded and loaded, 3 times | joined again every time; while it is joined, `kextunload` has to be run twice |
| the kext stopped while a program held it and then sent it commands | the commands fail, no panic |
| 2 restarts with the network joined | no hang, no panic, 47 and 50 of 50 pings after them |
| 20 minutes at one ping per second | 1,138 of 1,200 answered, 1 join, 0 losses, 1,256 of 1,261 frames acknowledged, no error |
| the group key | changed once by the access point in those 20 minutes, accepted, and the link held |
| the power estimates | CCK 2.5 dBm throughout; OFDM 2.5 dBm, and 3.5 dBm after some joins; the limit is 10 dBm |

A build of the same driver with switches for tests, loaded by hand, tripped what does not happen by itself. Two earlier versions of the driver were also tested: the one the image was made with, and one that offered the chip all 32 receive buffers.

| Check | Result |
|---|---|
| the attenuation, read back from the chip | baseband 11 and radio 15 with the interface up, during a scan and once joined; during the first two the address filter holds a local address that is not a group's |
| the driver held up for 4 seconds, twice | 31 frames waiting each time; reception goes on, the network is kept, 92 and 95 of 100 pings |
| the same with the earlier version that offered the chip all 32 buffers | reception hangs, the network is lost by missing beacons and joined again, both times |
| 1,000 interrupts without a cause | the chip is off, the state is idle; a new join works |
| no CCK estimate any more | after 32 frames the chip is off in the same interrupt, with a MAC that says it has stopped and with one that does not, whose microcode is halted; a new join works |
| the network's beacons not counted any more | lost after 6 seconds, looked for again 2 seconds later and joined |

These ran with the earlier versions of the driver and were not repeated:

| Check | Driver | Result |
|---|---|---|
| pings of 1,400 bytes | the image's | 49 of 50 |
| `wifi join`, typed | the one with all 32 buffers offered | joined 2 seconds after the passphrase, 17 of 20 pings |
| `wifi save`, typed, into a file given with `-c` | the one with all 32 buffers offered | the file equals the one that `wifi start` joins from, belongs to root with mode 600; `wifi start` joins from it, and refuses it with mode 644 |
| the access point's network switched off and on, 5 minutes apart | the one with all 32 buffers offered | the access point ended the association; the driver looked for the network again after 2, 4, 8, 16, 32 and then 60 seconds, and joined it within 2 seconds of hearing it, on the other channel that the access point had chosen; 19 of 20 pings |
| 70 minutes at one ping per second | the image's | 3,988 of 4,200 answered, 1 join, 0 losses, 4,393 of 4,393 frames acknowledged, no error |

Between 1% and 8% of the pings of each five-minute round were lost. The cause is not established.

## What is missing

- Not tested: `wifi save` onto `/etc/wifi.conf`; the decryption of a group frame with a changed group key; a run of more than about 75 minutes; a copy over SSH.
- The power limit's reaction to a real rise in power cannot be tested without exceeding it.
- Met only in the tests without the chip: a frame in fragments, a group key of index 0, a beacon with several limits or a negative one for its country, more than 64 networks at once, and a driver without memory for the firmware.
- The radio's local oscillator is not calibrated, which bwn and b43 do at each attenuation for a cleaner signal. What the driver reports of its power is an estimate from the chip's detector that no instrument has checked.
- Frames from the access point are lost on the way to the iMac: at 50 ms, about 5% of pings of 56 bytes and 1 to 2% of pings of 1,472 bytes, replies to the iMac's own pings and pings from another computer alike. A test build that counts the receive ring and the gaps in the access point's packet numbers found the ring never near full, and nothing of the driver's own outstanding when a frame was lost. Leopard's driver in the same place, in the same hour, loses as many. The cause is not known.
- WPA2 only, with CCMP for pairwise and group keys: no WPA, WPA3, TKIP, WEP, open or hidden networks, and no 802.1X.
- No reassembly: a frame that comes in fragments is dropped.
- No roaming between access points of one network: after a loss, the driver scans again and takes the strongest.
- No protection of OFDM frames by an RTS or a CTS first: on a network that asks for it, the driver sends in CCK only.
- No case for a network whose beacon announces no CCK rate, as an access point set to 802.11g only does: the driver still starts at 11 Mbit/s there, keeps the CCK steps, and sends key and management frames at 1 Mbit/s.
- No power save, no 802.11n, no second band, no access point or ad hoc mode.
- No encryption by the chip, since OpenFWWF has none.
- No setting of the country: the driver keeps to the network's own announcement, and to 1 to 11 without one.
- The DHCP client does not read the network's name, since bootp is built without its Wi-Fi part ([D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69)).
- Only the iMac has run it. Other PowerPC Macs carry other Wi-Fi chips, or this one on another board. No Wi-Fi chip other than the BCM4318 is driven, though others with the same 802.11 core could follow.
- No run of `build-image` from an empty folder has finished with the Wi-Fi steps; each was run on its own.

## Where to look

- [replacements/OpenBCM43/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/), above by file, with its [LICENSE](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/LICENSE) and `test/run.sh`, which builds and runs the tests.
- [D129](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d129), [D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130) and [D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69) in DEVIATIONS.md.
- [scripts/assemble-openfwwf](https://github.com/nyg/PowerDarwin/blob/master/scripts/assemble-openfwwf), [manifest/openfwwf.sha256](https://github.com/nyg/PowerDarwin/blob/master/manifest/openfwwf.sha256), and the `openfwwf` and `firmware` steps of [manifest/build-order](https://github.com/nyg/PowerDarwin/blob/master/manifest/build-order).
- [hardware/powermac12-1.md](https://github.com/nyg/PowerDarwin/blob/master/hardware/powermac12-1.md) and [RESOURCES.md](https://github.com/nyg/PowerDarwin/blob/master/RESOURCES.md): the iMac's chip, and the other projects' code and papers.
- In IONetworkingFamily-47.3: `IONetworkController.cpp`, `IOEthernetController.cpp` and `IOGatedOutputQueue.cpp`, and the private headers `IONetworkController.h` and `IONetworkInterface.h`. In AppleGMACEthernet-159.3.1: `UniNEnet.h`, for `__MBUF_TRANSITION_`. In configd-212.2: `Plugins/KernelEventMonitor/eventmon.c`, which carries the link's state to the DHCP client.
- In bison-13: `patches/relative_path.diff`, for `gm4`.
- [Wi-Fi: the chips, the closed parts and the open ones](wifi.md), [Ethernet, DHCP and SSH](../system/network.md), for the network path the driver joins, and [What stays closed](what-stays-closed.md), for what remains closed.
