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

A limit on the transmit power has to cover everything that leaves the antenna. The driver sends its own frames with CCK only, and its first check of the power read only the detector's CCK words. But the microcode acknowledges each frame it receives, in the modulation in which it came, and an access point sends data with OFDM to a station that offers it. So the chip also sends OFDM, which the driver does not ask for frame by frame. The driver reads the OFDM detector as well, every fourth such frame, and stops transmitting when 32 have passed without a reading ([The limits on transmitting](../synthesis/openbcm43.md#the-limits-on-transmitting)).

### A repeated message

The tests of the supplicant found that when the access point repeated the handshake's first message, the driver drew a new nonce, so that an answer still on its way no longer matched its keys. A repeated message with the same nonce now gets the same answer.

## How it was proved

### The build and the image

OpenBCM43 builds in 11 seconds with the release's `gcc` 4.0, with no warning under `-Werror`. `check-image` found that of the image's 29,606 files only those that `make-test-image` writes, and the documents, came from outside the Roots.

### On any computer

`replacements/OpenBCM43/test/run.sh` builds the cryptography, and the station with a mock chip under it, as ordinary programs, with the address and undefined-behaviour sanitisers: 93 and 186 checks, with no failure. Another 29 check, against a mock chip whose engines stop or do not, the order in which the driver switches it off. They test nothing of the chip.

### In QEMU

QEMU has no Broadcom Wi-Fi chip. The image boots in `mac99` to a single-user shell and to the first-boot prompt. `kextload` links and loads the kext on PowerDarwin's kernel, where nothing attaches. `wifi status` and `wifi scan` say that there is no Wi-Fi interface, `wifi start` does nothing without a settings file, and `system.log` has nothing from the job or the kext.

### On the iMac

The image was installed on an internal partition with `install-image`, and the network was one with WPA2, a pre-shared key and CCMP:

| Check | Result |
|---|---|
| the driver | loads from kextd, attaches `en1`; Ethernet stays `en0` |
| `wifi scan` | 9 networks heard, with nothing transmitted |
| `wifi start` | joined in 3 seconds, address by DHCP on `en1` |
| pings over `en1` | 96 of 100 of 56 bytes and 49 of 50 of 1,400 bytes |
| a download over `en1` | 10,485,760 bytes at 691 kB/s |
| frames after these | 5,375 sent, all acknowledged; no transmit, receive or decryption error |
| `wifi join`, typed | joined 2 seconds after the passphrase, 17 of 20 pings |
| `wifi save`, typed, into a file given with `-c` | the file equals the one that `wifi start` joins from, belongs to root with mode 600; `wifi start` joins from it, and refuses it with mode 644 |
| `wifi leave` | idle, nothing sent in the next 10 seconds, the address gone within 20 |
| the access point's network switched off and on, 5 minutes apart | the access point ended the association; the driver looked for the network again after 2, 4, 8, 16, 32 and then 60 seconds, and joined it within 2 seconds of hearing it, on the other channel that the access point had chosen; 19 of 20 pings |
| `ifconfig en1 down` and `up`, 20 times | joined again every time, 78 of 100 pings sent within seconds of the join |
| the kext unloaded and loaded, 3 times | joined again every time; `kextunload` has to be run twice |
| 5 restarts with the network joined | no hang, no panic; joined at boot about 8 seconds after the kernel started; 45 to 49 of 50 pings |
| 2 downloads of 10,485,760 bytes over `en1` | 484 and 610 kB/s, 9,971 of 9,971 frames acknowledged, no error |
| 70 minutes at one ping per second | 3,988 of 4,200 answered, 1 join, 0 losses, 4,393 of 4,393 frames acknowledged, no error |
| the group key | changed once by the access point in those 70 minutes, accepted, and the link held |
| the power estimates | CCK 2.5 dBm throughout; OFDM 2.5 dBm, and 3.5 dBm after two of the restarts; the limit is 10 dBm |

Between 3% and 8% of the pings of each five-minute round were lost. The cause is not established.

## What is still missing

- Not tested: a loss by missing beacons, since the access point of the test ended the association itself; `wifi save` onto `/etc/wifi.conf`; the decryption of a group frame with a changed group key; a run of more than about 75 minutes.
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
