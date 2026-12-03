# FireWire

## What you will learn

- What FireWire is: nodes, bus resets, self-ID packets, config ROMs and SBP-2.
- How an OHCI-1394 controller is driven: asynchronous DMA contexts and physical requests.
- What a link driver does in IOFireWireFamily, and why an iMac G5 (`PowerMac12,1`) has none from Apple under Darwin 9.
- How OpenFWOHCI fills in IOFireWireFamily's `IOFireWireLink` for the iMac's controller, and the class that the family's published source leaves out.
- What has been shown on the iMac, and what is untested.

## What works

On the iMac, IOFireWireFamily and OpenFWOHCI, an open driver for the iMac's FireWire controller, load at boot, and with nothing plugged in the FireWire bus comes up: one bus reset, the iMac's own node alone, at S400. OpenFWOHCI unloads and loads again by hand. IOFireWireSBP2 and IOFireWireSerialBusProtocolTransport, which carry a disk's SCSI commands, are on the image too.

No FireWire device has been tested. Reading a device's config ROM, SBP-2 and physical requests are all unproved, and so no FireWire disk is known to mount. FireWire audio and video devices cannot stream, since OpenFWOHCI has no isochronous DMA.

QEMU's `mac99` has no K2 ([PowerPC Macs and QEMU's mac99](../background/powerpc-macs.md#what-it-can-and-cannot-test)), and OpenFWOHCI matches only the K2's controller, so it has nothing to drive there.

## The bus

FireWire, IEEE 1394, is a serial bus for disks, cameras and audio devices. Up to 63 nodes share a bus, joined by cables in a tree, and each node has a PHY, which drives the cables and arbitrates for the bus, and usually a link, which sends and receives packets through its PHY. Whenever a device is plugged in or removed, the bus resets: every PHY forgets the tree, the nodes find it again, and each PHY sends a self-ID packet that says what node number it took, how many ports it has and how fast it can talk. After a reset every node knows every other, and the software above starts over from the new list.

Nodes talk in two ways. Asynchronous transactions read, write or lock a 48-bit address on another node, with a request and a response that each carry a transaction label. Isochronous streams send data at a fixed rate every 125 µs, for audio and video. Every node also publishes a config ROM at a fixed address, which says who made it and what units it holds; a FireWire disk's unit says that it speaks SBP-2, which carries SCSI commands over the bus. An SBP-2 disk reads its commands, called ORBs, from the host's memory, and writes its data there, by sending asynchronous requests to the host's own addresses.

## The controller

Most FireWire controllers of the 2000s follow the 1394 Open Host Controller Interface, OHCI-1394 (not to be confused with USB's OHCI): one register layout and one DMA model for any maker's chip. The host gives the controller chains of descriptors in memory, and four DMA contexts carry asynchronous packets, one each to send requests, send responses, receive requests and receive responses. A controller can also answer requests for host memory by itself: physical requests, which reach the host's memory directly when the node that sends them is let through the controller's physical request filter. That is how SBP-2 disks reach their ORBs and data.

The iMac's controller is part of the K2 I/O controller ([PowerPC Macs](../background/powerpc-macs.md)): the device tree's `firewire@E`, compatible `pci106b,52`, PCI class `0c0010`, with 4 KB of registers and interrupt `0x27`. Its `Version` register reads OHCI 1.0, and its PHY says it is a 1394a PHY with two ports and a top speed of S400, 400 Mbit/s. A driver turns its clock on through `EnableFireWireClock`, a platform function that our AppleK2 publishes.

## The family and its link driver

IOFireWireFamily splits a FireWire stack in two. The family's `IOFireWireController` does everything that does not depend on the chip: it scans the bus after each reset, reads config ROMs, publishes a nub for each device and unit, retries transactions and manages the bus. A link driver, a subclass of `IOFireWireLink`, does everything that does: it resets the chip, turns self-ID packets into the family's list, sends and receives packets, and sets the physical request filter. `IOFireWireLink` has 33 pure virtual functions, which a subclass must write. The link creates the controller with `createController`, attaches it and starts it; the controller then calls back through those functions.

Above the family, IOFireWireSBP2 speaks SBP-2, and IOFireWireSerialBusProtocolTransport carries its SCSI commands to the SCSI family, as the transports of USB and ATAPI do ([Disks, CDs and file systems](disks.md#scsi-everywhere)).

The iMac's controller needs a link driver, and Apple's, `AppleFWOHCI`, is a plug-in of IOFireWireFamily that neither its source nor any later release holds: it is closed, and without it no FireWire device appears. OpenFWOHCI takes its place ([D119](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d119), below).

## OpenFWOHCI

[replacements/OpenFWOHCI/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenFWOHCI/) is a new kext, under the MIT licence ([D119](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d119)), about 1,600 lines of C++ in `OpenFWOHCI.cpp` (the chip, its interrupts and its power), `Async.cpp` (the DMA contexts) and `OHCI.h` (the register layout). The registers, bits and descriptor formats come from the OHCI 1.1 specification; FreeBSD's `fwohci.c`, under the BSD licence, and Linux's `firewire-ohci`, under the GPL, were read for facts about real chips. No code comes from either.

### Matching and start

Its personality matches an `IOPCIDevice` with `IOPCIMatch` `0x0052106b`, the K2's controller only. `start` turns the clock on through `EnableFireWireClock`, maps the registers, resets the chip and waits until its link power status bit reads back as set, before it touches any other register. It reads the controller's GUID, the node's 64-bit unique ID, from the chip or from the device tree's `local-guid`, probes the PHY, allocates its DMA buffers and its work loop, joins power management with the family's two power states, and creates and starts the controller. When the family turns the link's power on, `setLinkPowerState` programs the chip: the bus options, the first config ROM, the self-ID buffer, the retry limits, the DMA contexts, the interrupts, and last the link enable bit, which lets the chip take part in bus resets.

It logs one line:

```text
OpenFWOHCI: OHCI 1.0, PHY 001018:035462, 1394a, 2 ports, S400
```

The four numbers are published as `OHCI Version`, `PHY Vendor_ID` and `PHY Device_ID` in the IORegistry.

### Bus resets and self-IDs

The interrupt filter, at the K2's interrupt, reads and clears the chip's events and leaves the bus reset event masked until the self-IDs arrive; the work loop handles the rest. On a bus reset it tells the family, stops both send contexts and fails what they held, so that the family retries it. When the chip has written the self-ID packets into its buffer, the driver checks their generation before and after copying them, splits its own packets from the others, builds its own from the PHY's registers if the chip did not store them, and hands both lists to `processSelfIDs`. A new config ROM given by `updateROM` takes effect at the next reset, as OHCI requires.

### Asynchronous packets

Each send context has a ring of slots, each with room for up to three descriptors and a 2 KB payload: a packet's header goes in an immediate descriptor, and its payload, copied from the family's memory descriptor, in the next one. Responses carry the time after which the chip drops them, which OHCI asks of every response. The driver builds each header from the family's call in host order and writes it little-endian, as OHCI expects; payloads stay in bus order. When a slot's status comes back, the driver turns the chip's event code into the acknowledgement the family expects, `kFWAckComplete` or `kFWAckPending` for instance, and calls `gotAck`.

Each receive context is a ring of sixteen 4 KB buffers that the chip fills one packet after another, with a trailer giving the speed and the event. The driver copies each packet out across buffer ends, turns its header to host order and passes it to `processRcvPacket`, then gives the emptied buffers back to the chip.

PHY packets go out on the request context. The family sends them, such as the one that sets every PHY's gap count, and the driver waits for a queued one to leave before it starts a bus reset.

### Physical requests

SBP-2's buffers are `IOFWPhysicalAddressSpace` objects, which the family maps through the U4's DART, the iMac's I/O memory map ([PowerPC Macs](../background/powerpc-macs.md)), so that each has a 32-bit bus address. `setNodeIDPhysicalFilter` opens or closes the chip's physical request filter for one node or for all, and the chip then answers that node's reads and writes of those addresses by itself.

### Its kernel interface

OpenFWOHCI names the 9.0 versions of `com.apple.kpi.iokit`, `com.apple.kpi.libkern` and `com.apple.kpi.mach` as its kernel libraries, since they export `IODMACommand`. `com.apple.kernel.6.0`, the interface of Mac OS X 10.2, predates `IODMACommand`: a kext that names it fails `kextload -n -t` with two undefined symbols, `IODMACommand::withSpecification` and `IODMACommand::OutputHost32`.

### Unloading

The family's controller retains its link in `init` and releases it in `free`, so OpenFWOHCI releases the controller in `stop`, once the link is powered down. Released only in OpenFWOHCI's own `free`, the controller and the link hold each other and neither is freed: `kextunload` then takes the instance out of the IORegistry but leaves the kext loaded, with `OpenFWOHCI has 1 instance(s)`. Termination runs apart from `kextunload`, so the first `kextunload` after a load still finds the instance, and the second unloads the kext.

### What it leaves out

OpenFWOHCI has no isochronous DMA: `createDCLProgram` returns none and `asyncStreamTransmit` returns `kIOReturnUnsupported`, so FireWire audio and video devices cannot stream. It does not drive other controllers, and it has no sleep or wake handling, which the image does not support anyway.

## How it is built

darwinbuild builds OpenFWOHCI from its Makefile in 7 seconds, and IOFireWireFamily 349.4.0, with [D120](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d120)'s patch, in 1 minute 51 seconds, with the one warning that the unpatched family also gives (`'newGap' may be used uninitialized`). IOFireWireSBP2 and IOFireWireSerialBusProtocolTransport build as published. The image holds the four FireWire kexts.

## What differs from Apple's

### OpenFWOHCI in place of `AppleFWOHCI` (D119)

Without a link driver, no FireWire device appears on the iMac, and Apple's is closed. Rule 2 puts Apple's own code before new code ([The rules](../method/rules.md#rule-2-the-smallest-fix-in-this-order)), so the project looked for Apple's link driver before writing one. Apple never published `AppleFWOHCI`, nor `AppleLynx`, its driver for older controllers: none of IOFireWireFamily's 54 tags on GitHub, from 37 to 492, nor xnu's tags, nor the 2015 index of opensource.apple.com's tarballs, nor the Darwin 0.x to 1.4 project lists holds one. Darwin 1.0's xnu has the family in `iokit/Families/IOFireWire/` and no controller driver. Darwin 1.0's and 1.2.1's release notes list FireWire devices as unsupported, and darwinbuild's list for Mac OS X 10.4 has AppleFWOHCI 244.4.0 among its binary drivers.

With no source and no fix of Apple's to take, rule 2 leaves a closed part's feature out or writes an open replacement. [D119](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d119) is that replacement, OpenFWOHCI ([above](#openfwohci)).

### `IOFWSimplePhysicalAddressSpace`, written anew (D120)

SBP-2 keeps its ORBs in an `IOFWSimpleContiguousPhysicalAddressSpace`, whose superclass is `IOFWSimplePhysicalAddressSpace`. Leopard's own family defines that class, but its source file, `IOFireWireFamily.kmodproj/IOFWSimplePhysicalAddressSpace.cpp`, holds only a copyright line in 349.4.0, and so it does in every release from 344.4.0 to 492. Built as published, our IOFireWireFamily has the subclass but leaves the superclass's vtable and metaclass undefined. An image with the four FireWire kexts then boots cleanly, but logs:

```text
kextd[22]: a link/load error occured for kernel extension /System/Library/Extensions/OpenFWOHCI.kext
```

Loading the family by hand showed that it was the family itself that failed:

```text
Can't find superclass for 40IOFWSimpleContiguousPhysicalAddressSpace : 30IOFWSimplePhysicalAddressSpace
```

In 338.4.0 the file is complete, but its code sits inside `#ifndef _OPEN_SOURCE_` and it has no licence notice, so the project does not use it. The class is small, and its header and its subclass's source are published. [D120](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d120) writes it anew in a patch to 349.4.0: `init` allocates the address space's buffer with `IOBufferMemoryDescriptor`, physically contiguous when asked, and hands it to `IOFWPhysicalAddressSpace::initWithDesc`, which maps it; `getVirtualAddress` returns it; `free` releases it.

## How it is proved

### On the build machine

With D120, `kextload -n -t` on the build machine says that the family, IOFireWireSBP2 and IOFireWireSerialBusProtocolTransport "appear to be loadable".

### On the iMac, with no FireWire device

Boots of the image ran on the iMac with nothing plugged into its FireWire port.

A boot with the patched family loaded the family (version 3.4.9, from 349.4.0) and OpenFWOHCI 4 seconds after `kextd` catalogued its 109 personalities. The registry then showed one bus reset handled, `FireWire Generation ID` 1, the iMac's own self-ID packet alone, `0x807fc052`, the local node at `FireWire Node ID` 65472 (`0xffc0`, node 0 of the local bus), and `FireWire Speed` 2 (S400). The generation was still 1 a minute after boot, so no further reset had happened. `system.log` held, besides OpenFWOHCI's own line, only the lines that a clean boot leaves ([launchd, startup and the system log](startup.md#what-is-left-in-the-system-log)). That boot ran an OpenFWOHCI that released its controller only in `free`.

Another boot ran the build that releases it in `stop`, copied into the image by hand. It loaded the same way. `kextunload` and `kextload` of OpenFWOHCI then ran twice in a row: each time the kext unloaded, the family's controller, link and work loop were freed, as the kernel's instance counts showed, and the new instance brought the bus up again, at generation 1 with the same self-ID. The build in the repo is that build, made again by darwinbuild.

## What is missing

- No FireWire device has been tested: reading a device's config ROM, SBP-2 logins, physical requests, a disk mounting read-only and read-write, unplugging it and plugging it in again, and a restart with a disk attached.
- No isochronous DMA: FireWire audio and video devices cannot stream.
- OpenFWOHCI drives one controller on one machine. Other Macs' FireWire controllers are untested and not matched.
- No sleep or wake handling.
- `kextunload` needs two attempts after a load ([Unloading](#unloading)).
- At one boot of the iMac from a USB key, OpenFWOHCI logged `PHY register 5 read timed out` in place of its line naming the FireWire PHY, though the controller and its local node still attached ([Booting](booting.md#a-usb-key-on-the-imac)); this was seen once and not followed up.

## Where to look

- [replacements/OpenFWOHCI/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenFWOHCI/), and [D119](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d119), its row.
- [patches/IOFireWireFamily-349.4.0/0001-simple-physical-address-space.patch](https://github.com/nyg/PowerDarwin/blob/master/patches/IOFireWireFamily-349.4.0/0001-simple-physical-address-space.patch) and [D120](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d120).
- In IOFireWireFamily-349.4.0: `IOFireWireFamily.kmodproj/IOFireWireLink.h`, the link's interface; `IOFireWireController.cpp`, whose `init` retains the link and `free` releases it; `IOFWPhysicalAddressSpace.cpp` and `IOFWSimpleContiguousPhysicalAddressSpace.cpp`, the classes around the missing one.
- In AppleKeyLargo-172.3.1: AppleK2's `EnableFireWireClock` platform function.
- The 1394 Open Host Controller Interface specification, release 1.1; FreeBSD's [`sys/dev/firewire/fwohci.c`](https://github.com/freebsd/freebsd-src/blob/main/sys/dev/firewire/fwohci.c); Linux's [`drivers/firewire/ohci.c`](https://github.com/torvalds/linux/blob/master/drivers/firewire/ohci.c), read for facts only.
- [hardware/powermac12-1.md](https://github.com/nyg/PowerDarwin/blob/master/hardware/powermac12-1.md): `IOFireWireFamily` among the open drivers, and `AppleFWOHCI` among the closed ones.
- [Disks, CDs and file systems](disks.md), for the SCSI family that SBP-2 disks reach through IOFireWireSerialBusProtocolTransport.
