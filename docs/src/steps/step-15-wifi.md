# Step 15: Wi-Fi

## What you will learn

- What stands between an iMac G5 (`PowerMac12,1`) and a Wi-Fi network once every closed part is left out.
- How the image gets a firmware for the Wi-Fi chip from source, with an assembler built for the purpose.
- What failed on the way, in the build and in the design, and how each was settled.
- How the step was proved in QEMU and on the iMac, and what no test has covered.

## The goal

Step 15's goal is: "On the iMac G5, PowerDarwin joins a WPA2 network through its built-in AirPort Extreme, at boot, and gets an address by DHCP."

Until this step the image's only network was Ethernet ([Step 3, part 2](step-3-network-and-ssh.md)). The firmware on the image is open and built from its source in the build, as rule 5 asks of everything there.

## Background: three closed parts

A Wi-Fi network needs more of a Mac than Ethernet does. The frames are encrypted, the station has to prove that it knows the key before it may send any, and the chip runs a program of its own. Leopard covers this with three kinds of closed code: the 802.11 family with the chip's driver, the framework and daemons that join networks, and the firmware that the driver loads into the chip. [Wi-Fi: the chips, the closed parts and the open ones](../synthesis/wifi.md) describes them, the iMac's Broadcom BCM4318, and the open code there is for it.

Nothing of it has an Apple source to build, so rule 2's last clause applies: the project writes a replacement. The replacement for the firmware is not the project's own: it is OpenFWWF, of the University of Brescia.

## What was built

- OpenBCM43 ([D129](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d129)): a kext that drives the chip, with the 802.11 station and WPA2's handshakes and cipher inside it, the command `wifi`, and a launchd job that joins the saved network at boot. [OpenBCM43](../synthesis/openbcm43.md) explains it.
- OpenFWWF 5.2 ([D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130)): the three firmware files, assembled by [scripts/assemble-openfwwf](https://github.com/nyg/PowerDarwin/blob/master/scripts/assemble-openfwwf) and put in `/usr/share/firmware/openfwwf`.

[manifest/build-order](https://github.com/nyg/PowerDarwin/blob/master/manifest/build-order) ends with the three lines that make them. The last is a kind of step of its own, `firmware`, since darwinbuild does not run it:

```
stage openfwwf 5.2
build OpenBCM43 1.0
firmware openfwwf 5.2
```

## What broke, and how it was fixed

### The network buffer has two types

The first darwinbuild of OpenBCM43 stopped in the code that takes packets from the kernel and gives them back:

```
Data.cpp:102: error: no matching function for call to 'OpenBCM43::freePacket(__mbuf*&)'
Data.cpp:209: error: cannot convert 'mbuf*' to '__mbuf*' in initialization
```

A network buffer is an mbuf. Leopard's kernel programming interface names it by an opaque type, `mbuf_t`, which is `__mbuf *`, and IONetworkingFamily 47.3's private headers still use the old `struct mbuf *` unless `__MBUF_TRANSITION_` is defined. The family's binary exports its functions with the opaque type. AppleGMACEthernet defines the macro at the top of `UniNEnet.h`, "to migrate to opaque mbufs", and OpenBCM43's Makefile defines it for the same reason.

### The assembler's tools

b43-tools' assembler is built with flex and bison. The 9L30 list has both, flex 20.3 and bison 13, as upstream tarballs with Apple's patches, so the script builds those rather than use the build machine's. Two things were in the way:

- flex's `all` target needs `help2man`, which Leopard does not have, for a manual page. The script builds the `flex` target alone.
- Apple's patch to bison makes it run `gm4` from the folder it was installed in. With none there, bison stops with exit code 141 and no message. The script links the build machine's `gm4` next to it.

The release's `gcc` 4.0, run from its Root, compiles all of it, and also preprocesses the firmware's source. The three files that come out have the SHA-256 recorded in [manifest/openfwwf.sha256](https://github.com/nyg/PowerDarwin/blob/master/manifest/openfwwf.sha256), and the script stops if they do not.

### The chip answers by itself

A limit on the transmit power has to cover everything that leaves the antenna. The driver sends its own frames with CCK only, and its first check of the power read only the detector's CCK words. But the microcode acknowledges each frame it receives, in the modulation in which it came, and an access point sends data with OFDM to a station that offers it. So the chip also sends OFDM, which the driver does not ask for frame by frame. The driver reads the OFDM detector as well, every fourth such frame, and it counts the frames of each modulation, sent or answered, that pass without a reading: at 32 it switches the chip off ([The limits on transmitting](../synthesis/openbcm43.md#the-limits-on-transmitting)).

### A full ring that looked empty

The chip says which receive buffer it will fill next, and the driver reads up to there. The driver used to offer the chip all 32 buffers. When it was held up for as long as 32 frames take, the chip filled every one and came round to where the driver stood, so the ring looked empty: reception hung until the station missed its beacons for 6 seconds and joined again. With the driver held up for 4 seconds on purpose on the iMac, that happened each time. The driver now keeps one buffer back from the chip, and after the same 4 seconds it goes on receiving.

### A repeated message

The tests of the supplicant found that when the access point repeated the handshake's first message, the driver drew a new nonce, so that an answer still on its way no longer matched its keys. A repeated message with the same nonce now gets the same answer.

## How it was proved

### The build and the image

OpenBCM43 builds in 14 seconds with the release's `gcc` 4.0, with no warning under `-Werror`. The image was made with the driver of commit [`db03c2f`](https://github.com/nyg/PowerDarwin/commit/db03c2f), and the driver's later versions were put on the installed partition in its place. `check-image` found that of the image's 29,606 files only those that `make-test-image` writes, and the documents, came from outside the Roots.

### Without the chip

`replacements/OpenBCM43/test/run.sh` builds the cryptography, and the station with a mock chip under it, as ordinary programs, with the address and undefined-behaviour sanitisers, any report of which fails the run: 98 and 307 checks, with no failure. Another 53 check the interrupts, the receive ring and the stops of transmission against a mock chip, and 29 the order in which the driver switches it off, with engines that stop or do not. The same checks pass, without the sanitisers, on the iMac under Leopard, whose processor is big-endian. They test nothing of the chip.

### In QEMU

QEMU has no Broadcom Wi-Fi chip. The image, with the driver of `db03c2f`, boots in `mac99` to a single-user shell and to the first-boot prompt. `kextload` links and loads the kext on PowerDarwin's kernel, where nothing attaches. `wifi status` and `wifi scan` say that there is no Wi-Fi interface, `wifi start` does nothing without a settings file, and `system.log` has nothing from the job or the kext.

### On the iMac

The image was installed on an internal partition with `install-image`, and the network was one with WPA2, a pre-shared key and CCMP. These ran with the driver of commit [`f7613e2`](https://github.com/nyg/PowerDarwin/commit/f7613e2) and the `wifi` of [`f4d3787`](https://github.com/nyg/PowerDarwin/commit/f4d3787):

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

A build of the same commit with switches for tests, loaded by hand, tripped what does not happen by itself:

| Check | Result |
|---|---|
| the attenuation, read back from the chip | baseband 11 and radio 15 with the interface up, during a scan and once joined; during the first two the address filter holds a local address that is not a group's |
| the driver held up for 4 seconds, twice | 31 frames waiting each time; reception goes on, the network is kept, 92 and 95 of 100 pings |
| the same with the driver of commit [`5a21204`](https://github.com/nyg/PowerDarwin/commit/5a21204), which offered the chip all 32 buffers | reception hangs, the network is lost by missing beacons and joined again, both times |
| 1,000 interrupts without a cause | the chip is off, the state is idle; a new join works |
| no CCK estimate any more | after 32 frames the chip is off in the same interrupt, with a MAC that says it has stopped and with one that does not, whose microcode is halted; a new join works |
| the network's beacons not counted any more | lost after 6 seconds, looked for again 2 seconds later and joined |

These ran with earlier versions of the driver and were not repeated:

| Check | Driver | Result |
|---|---|---|
| pings of 1,400 bytes | [`db03c2f`](https://github.com/nyg/PowerDarwin/commit/db03c2f) | 49 of 50 |
| `wifi join`, typed | [`5a21204`](https://github.com/nyg/PowerDarwin/commit/5a21204) | joined 2 seconds after the passphrase, 17 of 20 pings |
| `wifi save`, typed, into a file given with `-c` | [`5a21204`](https://github.com/nyg/PowerDarwin/commit/5a21204) | the file equals the one that `wifi start` joins from, belongs to root with mode 600; `wifi start` joins from it, and refuses it with mode 644 |
| the access point's network switched off and on, 5 minutes apart | [`5a21204`](https://github.com/nyg/PowerDarwin/commit/5a21204) | the access point ended the association; the driver looked for the network again after 2, 4, 8, 16, 32 and then 60 seconds, and joined it within 2 seconds of hearing it, on the other channel that the access point had chosen; 19 of 20 pings |
| 70 minutes at one ping per second | [`db03c2f`](https://github.com/nyg/PowerDarwin/commit/db03c2f) | 3,988 of 4,200 answered, 1 join, 0 losses, 4,393 of 4,393 frames acknowledged, no error |

Between 1% and 8% of the pings of each five-minute round were lost. The cause is not established.

## What is still missing

- Not tested: `wifi save` onto `/etc/wifi.conf`; the decryption of a group frame with a changed group key; a run of more than about 75 minutes.
- Met only in the tests without the chip: a frame in fragments, a group key of index 0, a beacon with several limits or a negative one for its country, more than 64 networks at once, and a driver without memory for the firmware.
- WPA2 with a pre-shared key and CCMP is all there is, on channels 1 to 11; [OpenBCM43](../synthesis/openbcm43.md#what-is-not-done-and-not-tested) lists what that leaves out.
- The radio's local oscillator is not calibrated, the transmit power stays at the lowest the driver can set, and what it reports is an estimate from the chip's detector that no instrument has checked.
- Only the iMac G5 has run it. Other PowerPC Macs carry other Wi-Fi chips, or this one on another board.
- `build-image` has not finished a run from an empty folder with the new steps; each was run on its own.

## Where to look

- [OpenBCM43](../synthesis/openbcm43.md) and [Wi-Fi: the chips, the closed parts and the open ones](../synthesis/wifi.md).
- [replacements/OpenBCM43/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenBCM43/), with its tests; [scripts/assemble-openfwwf](https://github.com/nyg/PowerDarwin/blob/master/scripts/assemble-openfwwf); [manifest/openfwwf.sha256](https://github.com/nyg/PowerDarwin/blob/master/manifest/openfwwf.sha256).
- [D129](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d129) and [D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130) in DEVIATIONS.md.
- In IONetworkingFamily-47.3: `IONetworkController.h` and `IONetworkInterface.h`. In AppleGMACEthernet-159.3.1: `UniNEnet.h`, for `__MBUF_TRANSITION_`.
- In bison-13: `patches/relative_path.diff`, for `gm4`.
