# Bluetooth: what works and what more would take

## What you will learn

- Which Bluetooth module an iMac G5 has, read from the machine in both of its modes, and why the host loads no firmware into it in HID mode.
- Why a Bluetooth keyboard paired under Leopard types on PowerDarwin's console, with no Bluetooth code on the image, and what was tried.
- Which parts of Apple's Bluetooth are published: none.
- What a Bluetooth stack of the project's own would take, layer by layer, and which open code it could follow.
- Four routes, checked against the five rules, and the stages of the one recommended.

The image has no Bluetooth driver and no Bluetooth stack: Apple's are closed ([What stays closed](what-stays-closed.md)). It still takes keys from a Bluetooth keyboard on an iMac G5 (`PowerMac12,1`), because the module shows itself as a USB keyboard and mouse when no Bluetooth driver talks to it. This chapter is a study of that, and of what more would take. Nothing in it changes the build. Each finding says where it comes from: the iMac's registry under PowerDarwin and under Leopard, Apple's published sources, the sources of other projects, or a test on the iMac. What was not checked is listed at the end.

## Words used here

Bluetooth is a short-range radio standard. A Bluetooth controller, here the module, speaks HCI, the host controller interface, with the computer: commands go out, events and data come back, and the standard says what they mean, so one driver works with any controller. Above HCI, the host runs L2CAP, which multiplexes data channels over a connection; SDP, which lists a device's services; RFCOMM, serial ports over L2CAP; and profiles, which use those layers for one purpose: HID for keyboards and mice, SPP for serial ports, PAN for networking. Two devices that have been paired share a link key, the secret that authenticates them when they meet again. A module in HID mode, also called HID proxy mode, runs the HID profile itself and shows the host an ordinary USB keyboard and mouse; in HCI mode it speaks HCI, and the host must run everything else.

## The hardware

### The module

Read from the iMac's registry with `ioreg` under PowerDarwin (the module in HID mode) and from Leopard's registry (in HCI mode), with Apple's developer note where it says so:

| | HID mode | HCI mode |
|---|---|---|
| USB IDs | `05ac:1000` (product 4096) | `05ac:8207` (product 33287) |
| Device class | 0, composite (the class is in the interfaces) | 224, subclass 1, protocol 1: Bluetooth |
| Interfaces | 0: HID boot keyboard (3/1/1), 1: HID boot mouse (3/1/2), one interrupt endpoint each | 0: Bluetooth, 3 endpoints; 1: Bluetooth, 2 endpoints; 2: class 254, subclass 1, device firmware upgrade, 0 endpoints |
| `bcdDevice` | `0x1965` (6501) | `0x1965` (6501) |
| Driver seen | `IOUSBCompositeDriver`, then `IOUSBHIDDriver` on both interfaces (PowerDarwin) | `CSRUSBBluetoothHCIController` (Leopard) |

In both modes it is on port 2 of the second OHCI controller's root hub (`usb@B,1`), location `0x2b200000`, at full speed, with no hub between: Apple's developer note for this model lists the Bluetooth module among the five ports of the USB controller. In HCI mode the port is marked `non-removable`. Apple's [iMac G5 developer note](https://developer.apple.com/library/archive/documentation/Hardware/Developer_Notes/Macintosh_CPUs-G5/iMacG5/Articles/iMacG5-0510_archi.html) calls the module Bluetooth 2.0 + EDR, and says it shares its two antennas with AirPort Extreme; the [Bluetooth note](https://developer.apple.com/library/archive/documentation/HardwareDrivers/Conceptual/HWTech_Bluetooth/Articles/BluToo_implementation.html) says it is a combined internal module, standard on the iMac G5. The registry agrees: the eight feature bytes that Leopard's driver publishes, last byte first, have the bits for EDR at 2 and 3 Mbit/s set and the bit for Secure Simple Pairing clear (the bit names as in NetBSD's `hci.h`).

### The chip

Leopard's driver is named `CSRUSBBluetoothHCIController`, and the module's firmware is CSR's: the driver publishes `FirmwareVersionString` `v1965`, the first two bytes of `FirmwareVersion` are `0x07ad`, which is 1965, and `bcdDevice` spells it in BCD. CSR is Cambridge Silicon Radio, now part of Qualcomm. CSR's build number 1965 is not in the list that BlueZ's old `csr.c` gives for CSR's builds, so which BlueCore chip it is was not established. The host loads no firmware for HID mode: no PowerDarwin code did, and the module works. In HCI mode its third interface is the USB class for firmware upgrades, which nothing here touches.

The module has no Bluetooth Low Energy: the bit for it is clear in the same feature bytes. A keyboard or mouse that speaks only Low Energy cannot work with it under any system.

### No firmware to load

Broadcom's Wi-Fi chip in the same Mac needs firmware loaded at every power-up; this module needs none in HID mode. For HCI mode, NetBSD's `ubt.c` has no firmware loading at all and `hid2hci` sends a CSR module nothing but the mode request, so none is expected there either, though HCI mode was not tried without Leopard's driver. On that footing a Bluetooth stack of the project's own would put no binary on the image and need no exception to rule 5.

## What Apple published

Nothing of its Bluetooth. Checked:

- `manifest/9L30.tsv`, its 386 projects, and darwinbuild's `9L30` list: no Bluetooth project. Of the darwinbuild repository's 41 build lists, from 7B85 (10.3) to 9L30, no list names one, by `grep` on the whole of its `plists/`.
- GitHub's apple-oss-distributions, all 509 repositories: none named for Bluetooth. A code search there for `IOBluetoothHCIController` finds only configd's `SCNetworkInterface.c`, which names the class to recognise Bluetooth modems. The published sources mention Bluetooth in `IOUSBFamily`, `IOHIDFamily`, `IOSerialFamily` and `xnu`, only as error domains, quirks and names.
- The quirk of use here: IOUSBFamily's `AppleUSBMergeNub` (349.4.3, `AppleUSBMergeNub/AppleUSBMergeNub.plist`) names four Apple modules, `BluetoothModule1` to `BluetoothModule4`, products `0x8203` to `0x8206`, and gives them one property, `kCallInterfaceCloseWithGate`. The iMac's `0x8207` is not among them.

So `IOBluetoothFamily`, its controller plug-ins, `IOBluetoothHIDDriver`, `blued` and `IOBluetooth.framework` are closed, in every release looked at. Leopard also switches the module between modes with a closed class, `CSRHIDTransition`, whose log lines are in `reference/imacg5/boot-kernel-log.txt`.

## HID mode, and what it gives today

### Who leaves the module in HID mode

Nothing does more than leave it alone. The module was in HID mode when PowerDarwin's registry was read. Leopard's driver takes it out of it, with a message `[Bluetooth::CSRHIDTransition] switchToHCIMode (legacy)` and then `transition complete.` (`reference/imacg5/boot-kernel-log.txt`). PowerDarwin has no such driver, so nothing takes it out. The registry of the running PowerDarwin shows it: the device `IOUSBCompositeDevice@2b200000` with `idVendor` 1452 and `idProduct` 4096.

### How the drivers attach

Our `IOUSBFamily` and `IOHIDFamily` attach as they do to any USB keyboard and mouse. Read from `ioreg` on the iMac under PowerDarwin:

1. `IOUSBCompositeDriver` takes the device, whose class is 0, and makes its two interfaces.
2. `IOUSBHIDDriver` takes interface 0 (class 3, subclass 1, protocol 1: a boot keyboard), with input reports of 8 bytes and an output report of 1 byte, the lights; and interface 1 (protocol 2: a boot mouse), with input reports of 3 bytes. Both are the generic personalities of `IOUSBHIDDriver.plist` and `IOUSBHIDDriverSafeBoot.plist`.
3. `IOHIDEventDriver` sits on each: `IOHIDKeyboard` on the first, `IOHIDPointing` on the second, both attached to `IOHIDSystem`.

On the console, where no program reads its events, IOHIDSystem hands each character to the kernel with `cons_cinput`, as it does for a wired keyboard ([Step 2](../steps/step-2-console-login.md)), so a Bluetooth keyboard types at `login:`.

### The test

Tried on an iMac G5 with a Keychron K3, a keyboard that keeps up to three pairings in slots chosen with Fn+1 to Fn+3, with no Bluetooth code on the image:

- paired under Leopard 10.5.8, in System Preferences, the keyboard typed on PowerDarwin's console after a plain Restart;
- it typed with its USB cable unplugged, so the keys came over Bluetooth;
- with the same keyboard, root logged in, and Return, Backspace, the arrows (which recall the last command), Shift and Control-C (which stopped `cat`) worked, and so did the Caps Lock light, which the host sends back to the keyboard;
- after `shutdown -h now`, ten seconds off with the mains connected and a start straight into PowerDarwin, the module was in HID mode (`ioreg`). The keyboard was silent until its slot was chosen again with a short press of Fn+1, and then typed.

PowerDarwin holds no link key, so the pairing is in the module, and it outlives a power-off. Pairing one slot of the K3 silenced another slot that had typed before, which fits a module that keeps one key per Bluetooth address and a keyboard whose slots share one; the slots' addresses were not all read. This is what a CSR module's persistent memory is for: BlueZ's `csr.c` (read for facts) lists among its settings sixteen slots for the link keys of paired devices, `PSKEY_LINK_KEY_BD_ADDR0` to `15`.

### What it does not give

- No pairing: a keyboard must be paired under Leopard, or another system that stores the pairing in the module. Nothing on PowerDarwin can pair one.
- No Bluetooth beyond HID: no serial ports, networking, headsets or file transfer.
- One keyboard was tested; several at once were not. A mouse was not tried, though its interface attaches; the console shows no pointer in any case.
- A device's keys reach the kernel only in HID mode, so anything that switches the module to HCI mode drops them until it is switched back.

### How to use it

1. Under Leopard, pair the keyboard in System Preferences, Bluetooth, as usual, and check that it types.
2. Start PowerDarwin.
3. Choose the keyboard's slot, if it has several, and type. If nothing appears, after a power-off for instance, choose the slot again with a short press: a long one starts a new pairing on many keyboards.

## What real Bluetooth would take

HCI mode gives everything else. The module is put into it with one USB control request: BlueZ's `hid2hci` sends a vendor request to the device with request 0, value 0 for HCI mode and 1 for HID mode, index 0 and no data (`usb_switch_csr`; GPL, read for facts). Its older device table lists `05ac:8207` as a module already in HCI mode, which is what the iMac's shows under Leopard, and `05ac:1000` as one in HID mode. The current udev rule of BlueZ names `05ac:1000` only. No source found says what the module does after the request, or whether it comes back to HID mode by the request with value 1, as the tables say it should. The module answers the request over its control endpoint, so it can be tried without a Bluetooth driver.

### The layers

Each layer, with the open code it could follow. Sizes are `wc -l` of the `.c` and `.h` files, at NetBSD's trunk of 28 November 2026 (`700801a`), FreeBSD's main of 29 November 2026 (`b13e404`) and BlueZ's master of 25 November 2026 (`79162c1`); they are what the projects carry, with their features for hardware and roles the iMac does not need.

| Layer | What it does | Where it would live | xnu and IOKit interface | Open code, licence and size |
|---|---|---|---|---|
| Mode switch | puts the module into HCI mode | user space or kernel | one control request on the device: `IOUSBDevice::DeviceRequest`, and the same call in `IOUSBLib.h` for programs | BlueZ `hid2hci` (GPL, facts only): `usb_switch_csr`, about 20 lines of it |
| USB transport | HCI over USB: commands on the control pipe, events on an interrupt pipe, data on bulk pipes, voice on isochronous ones | kernel, or a program through IOUSBLib | `IOUSBDevice`, `IOUSBInterface`, `IOUSBPipe`; for a program, the same pipes through IOUSBUserClient, whose kext the image loads | NetBSD `ubt.c` (BSD), 1,853 lines; FreeBSD `ng_ubt` (BSD), 2,803 |
| HCI | commands, events, connections, the host's view of a controller | kernel, or a program | none needed beyond the transport | NetBSD `netbt/hci_*.c`, 4,431 lines, with `hci.h` 2,631 (BSD); FreeBSD `netgraph/bluetooth/hci`, 6,176 |
| L2CAP | channels over a connection | same place as HCI | as a socket domain: `net_add_domain` (exported in `Unsupported.exports`), `mbuf` and socket KPI; or private calls to the profiles | NetBSD `l2cap_*.c`, 2,784 lines (BSD); FreeBSD `netgraph/bluetooth/l2cap`, 7,113 |
| SDP | finding the services of a device | user space | sockets, or calls to the tool | NetBSD `usr.sbin/sdpd` 3,324, `usr.bin/sdpquery` 2,513, `lib/libbluetooth` 5,661 (BSD) |
| Pairing and link keys | answering the PIN and storing the keys | user space, with the module's own store | HCI commands: PIN and link-key replies, and `Read`, `Write` and `Delete Stored Link Key` (`0x0c0d`, `0x0c11`, `0x0c12`) | NetBSD `bthcid` 1,132 and `btpin` 197 (BSD), `btkey` 824 |
| HID profile | a keyboard or mouse over L2CAP channels 17 and 19 | kernel | an `IOHIDDevice` subclass that publishes the device's report descriptor and calls `handleReport`, so `IOHIDEventDriver` and `IOHIDKeyboard` do the rest. IOHIDFamily 258.14 has no `IOHIDUserDevice`, so a program cannot make one | NetBSD `bthidev.c` 1,026, `btkbd.c` 618, `btms.c` 492, `bthub.c` 284 (BSD), with `btdevctl` 1,403 to configure it |
| RFCOMM and serial ports | `/dev/tty` over Bluetooth | kernel, or a program on a pty | IOSerialFamily's `IOSerialDriverSync` and `IOSerialStreamSync`, or a pty from user space | NetBSD `rfcomm_*.c`, 3,202 lines, and `rfcomm_sppd`, 714 (BSD) |
| PAN networking | an Ethernet-like interface | kernel | IONetworkingFamily's `IOEthernetController`, or the interface KPI, `ifnet_allocate` and `ifnet_attach`; xnu 1228 has no tap device | NetBSD `btpand` 2,618 (BSD); Linux's `net/bluetooth/bnep` 1,481 (GPL, facts only) |
| Voice | headsets | kernel | isochronous pipes, IOAudioFamily | NetBSD `sco_*.c` and `btsco.c`, 2,000 lines; not worth it on a console |

Linux's stack, `net/bluetooth`, is 74,875 lines and GPL, so it is a source of facts and not of code. FreeBSD's is written as netgraph nodes, 32,938 lines in all, and xnu has no netgraph, so NetBSD's, 15,829 lines in `sys/netbt` and 1,853 for `ubt`, is the one that fits: plain C with no framework underneath, under BSD licences, as OpenSMU follows NetBSD's `smu.c`.

### What xnu 1228.15.4 gives a kext

- A socket domain for L2CAP and RFCOMM, as NetBSD and Linux have: `net_add_domain`, `net_add_proto`, `pffinddomain` and the socket-buffer calls are exported, but in `Unsupported.exports`, which is allowed to change and which a new kext of the project's may use; `AF_MAX` is 37, so a domain takes a free number below it. A domain is not needed for a keyboard.
- `IOHIDFamily`: a subclass of `IOHIDDevice`, with `newReportDescriptor`, `handleReport`, `setReport` and `getReport`, is published in the project's own build.
- `IOSerialFamily` is built but not on the image, and `IONetworkingFamily` is on it.
- Character input to the console, with no HID at all: `TIOCSTI` on `/dev/console`, which root can use, and `cons_cinput`, exported in `Unsupported.exports`.

## The routes

### Route 1: HID mode only

Nothing written; the chapter's test is the proof.

| | |
|---|---|
| What the user gets | a keyboard, and probably a mouse, paired under Leopard |
| Rules | all kept: no code, no binary, no exception |
| Work | none |
| Main risk | pairing needs Leopard, which a Mac that runs only PowerDarwin does not have |

### Route 2: HID mode with a small tool that switches and pairs

A program in `replacements/`, beside `openplay`, that talks to the module through IOUSBLib: it switches the module to HCI mode, looks for a keyboard, pairs with it by PIN, stores the link key in the module with `Write Stored Link Key`, and switches back to HID mode. No L2CAP, no SDP and no kext: pairing authenticates the link before any channel is opened.

| | |
|---|---|
| What the user gets | route 1, without Leopard |
| Rules | rule 5 kept, no firmware and no binary. Rule 2's last clause: the tool is an open replacement for Leopard's closed pairing. Rule 3: a `closed-replacement` row. No deviation from rule 1 |
| Work | about 1,000 to 1,500 lines, going by what the layers above need of HCI and nothing above it; the mode switch and the inquiry first |
| Main risk | whether HID mode's firmware uses a key written by `Write Stored Link Key`, or keeps its pairings in a place of its own; and whether the module comes back to HID mode on the request, or only after a power cycle. Both are found in the first two stages, at small cost |

### Route 3: a full stack in the kernel

NetBSD's `netbt` and drivers ported, or written from their facts, as kexts.

| | |
|---|---|
| What the user gets | HID in HCI mode, RFCOMM serial ports and PAN networking, each a profile more |
| Rules | kept by rewriting in the project's own code; a port of NetBSD's BSD code is outside Apple's release, as for Wi-Fi, and rule 1 says the same of it |
| Work | the largest: 4,431 lines of HCI, 2,784 of L2CAP, 1,853 of transport and 2,420 of HID, 11,488 lines, about 15,100 with their headers, and 3,202 more for RFCOMM, before any user-space tool |
| Main risk | size, and kernel bugs on a machine whose panics need a restart; the gain over route 2, on a system with a console and no graphical interface, is a few profiles |

### Route 4: a stack in user space

A daemon that owns the module through IOUSBLib and runs HCI, L2CAP and HID itself, feeding a small kext or `TIOCSTI` on the console.

| | |
|---|---|
| What the user gets | HID in HCI mode without a full kernel stack, and any profile written later; crashes stay in the daemon |
| Rules | kept, with no binary; the daemon and its kext are open replacements |
| Work | about 6,000 to 8,000 lines, going by HCI and L2CAP above |
| Main risk | it must hold the device, so HID mode is lost, and the keyboard works only once the daemon runs: not in single-user mode, where HID mode is expected to work |

### A stack for keyboards only

Routes 3 and 4 need not be complete. A keyboard in HCI mode needs the transport, HCI, L2CAP, pairing and the HID profile, and no sockets, RFCOMM or PAN. NetBSD's code for those kernel layers is 11,488 lines, sockets included, which is an upper bound for one written for this use alone. It becomes the way to pair without Leopard if route 2's program proves impossible.

## How they compare

| Route | Keyboard at single-user and early boot | Pairing without Leopard | Serial, network | Kernel code | Rules broken |
|---|---|---|---|---|---|
| 1. HID mode only | expected if already paired, not tried | no | no | none | none |
| 2. HID mode with a pairing tool | expected, not tried | yes, if stored keys are used | no | none | none |
| 3. Stack in the kernel | no, until its kexts load | yes | yes | about 11,500 lines and up | none, if written by the project |
| 4. Stack in user space | no | yes | yes | a small kext or none | none, if written by the project |

## Verdict and recommendation

A Bluetooth keyboard paired under Leopard works on the iMac G5 with no Bluetooth code. The recommendation is route 1 as it is: a keyboard is paired under Leopard once, and needs no code after that. Route 2 is worth writing only for Macs that have no Leopard to pair under, and its first stage exists to find out whether it can work, before its second is written. A full stack is not recommended: this is a judgement of cost, since a system with a console and no graphical interface needs a keyboard first, and the other profiles have Ethernet, USB serial ports and `openplay` in their place.

## Decisions for the owner

1. Whether README.md and the hardware page say that a Bluetooth keyboard paired under Leopard works on the iMac G5, as the test shows.
2. Whether to write route 2's tool, and if so whether its first stage is tried on the iMac, with a USB keyboard and SSH at hand since the Bluetooth keyboard stops while the module is in HCI mode.
3. Whether a full stack, routes 3 or 4, is wanted at all. Recommended: no.
4. Whether to spend time on the tests left open below, which need a Bluetooth mouse, a second keyboard, or the keyboard at the Startup Manager.

## Stages

Each stage is useful on its own, and sizes are rough.

| Stage | What it gives | What it takes | Where it is proved |
|---|---|---|---|
| 0. HID mode | a keyboard paired under Leopard types at the console, after a restart and after a power-off | nothing: done, above | the iMac |
| 1. Switch | a program that puts the module into HCI mode and back, reads its version, and prints how many link keys it holds | IOUSBLib, one vendor request, five HCI commands; about 300 to 500 lines | the iMac, with a USB keyboard and SSH |
| 2. Pair | inquiry, connection, PIN, link key stored in the module | HCI pairing events, `Write Stored Link Key`; about 500 to 1,000 lines more | the iMac, with one keyboard that Leopard never paired: it must type after the switch back |
| 3. Later, if wanted | profiles beyond HID | routes 3 or 4 | the iMac |

If stage 2 shows that HID mode keeps its own pairings, route 2 ends there, and the choice is between route 1 and routes 3 and 4.

## Not verified

- That the module is in HID mode after every power-up: it was on both starts of PowerDarwin where it was read, one of them after a power-off. With the mains unplugged, which takes the module's standby power, the pairing was not tried.
- That `IOUSBLib.bundle`, through which a program reaches the USB device, is on the image: the registry names it and `IOUSBUserClient` is loaded, but the file was not looked for.
- That pairing needs nothing above HCI, as route 2 assumes; a keyboard may ask for more before it keeps the key.
- A mouse, and two devices at once.
- Whether a Bluetooth keyboard works in Open Firmware and the Startup Manager, and in the single-user shell.
- Which BlueCore chip the module is, and whether Apple's firmware updates change the HID mode.
- The request that switches modes, on this module: no one sent it here. That the USB device can be opened by a program while `IOUSBHIDDriver` holds its interfaces is also unverified.
- The module's Bluetooth range and its sharing of antennas with AirPort Extreme, from the developer note only.
- Whether devices that refuse the older PIN pairing can be paired at all, since the module lacks Secure Simple Pairing.
- Apple's old tarball site, which was not searched; GitHub, darwinbuild's lists and the project's own sources were.

## Where to look

- In IOUSBFamily-349.4.3: `IOUSBHIDDriver/IOUSBHIDDriver.plist`, `IOUSBHIDDriver/IOUSBHIDDriverSafeBoot.plist`, `AppleUSBMergeNub/AppleUSBMergeNub.plist`, `IOUSBFamily/Headers/IOUSBLib.h`, `IOUSBFamily/Headers/IOUSBDevice.h`. In IOHIDFamily-258.14: `IOHIDFamily/IOHIDDevice.h`, `IOHIDFamily/IOHIDKeyboard.cpp`, `IOHIDFamily/IOHIDPointing.cpp`, `IOHIDSystem/IOHIDSystem.cpp` (`cons_cinput`). In IOSerialFamily-32.2: `IOSerialDriverSync.h`. In xnu-1228.15.4: `config/Unsupported.exports`, `bsd/sys/socket.h`, `bsd/kern/tty.c`.
- [reference/imacg5/](https://github.com/nyg/PowerDarwin/blob/master/reference/imacg5/): `boot-kernel-log.txt`, with the two lines of `CSRHIDTransition`, and Leopard's list of loaded kexts.
- [hardware/powermac12-1.md](https://github.com/nyg/PowerDarwin/blob/master/hardware/powermac12-1.md) and [RESOURCES.md](https://github.com/nyg/PowerDarwin/blob/master/RESOURCES.md): the module's entries, NetBSD's `netbt` and `ubt`, FreeBSD's netgraph Bluetooth and BlueZ.
- [What stays closed](what-stays-closed.md), [PowerPC Macs](../background/powerpc-macs.md), [What's next](../steps/whats-next.md), [Step 2](../steps/step-2-console-login.md), for IOHIDSystem and the console.
