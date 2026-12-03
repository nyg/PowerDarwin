# Drivers: the platform, the root disk, USB and the console

## What you will learn

- How IOKit builds the chain of drivers from the machine to the root volume, in QEMU's `mac99` and on an iMac G5 (`PowerMac12,1`).
- Why AppleMacRISC4PE, the G5's platform driver, needs 66 register offsets, bit masks, shifts and version tests that the published source lacks ([D39](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d39)), and how ours compares with Apple's.
- Why the root disk's driver is Panther's IOATABlockStorage, not Leopard's ([D40](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d40)).
- How the USB and HID drivers bring a keyboard to the console, and a declaration that Apple's source export removed ([D35](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d35)).
- Why, with no window server, the console stops taking keys, and the fix from Mac OS X 10.6 ([D116](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d116)).

## What works

In QEMU and on the iMac, every driver on the way from the platform to the root volume is ours, built from Apple's source; the disk driver is Panther's IOATABlockStorage, since Leopard's was never published. In QEMU, a USB keyboard types at the console through our USB and HID drivers. On the iMac, our AppleMacRISC4PE runs the U4 north bridge and turns on its DART, the root disk is reached through our SATA drivers, and the console keeps its keys with no window server.

## From the kernel to the root disk

A driver is the code that knows one kind of hardware: which registers to read and write, which interrupts to expect ([Hardware and boot basics](../background/hardware-basics.md)). In xnu, drivers are IOKit objects in kexts. IOKit starts, for each node of Open Firmware's device tree, the driver whose `Info.plist` matches it best; that driver may publish new nodes, called nubs, for the devices behind it, and so on down. Families hold the code shared by a whole class of hardware: IOPCIFamily for PCI, IOATAFamily for ATA disks, IOStorageFamily for anything that holds blocks.

To mount the root volume, the kernel needs a chain of drivers from the machine itself to the disk's partition ([the boot chain](../background/boot-chain.md#the-root-device)). In QEMU, a boot with Leopard's drivers printed that chain in full:

```text
Got boot device = IOService:/MacRISC2PE/pci@f2000000/AppleMacRiscPCI/mac-io@C/AppleKeyLargo/ata-3@20000/KeyLargoATA/ATADeviceNub@0/AppleATADiskDriver/IOATABlockStorageDevice/IOBlockStorageDriver/QEMU HARDDISK QEMU HARDDISK/IOApplePartitionScheme/disk image@2
```

Read from left to right: the platform driver (AppleMacRISC2PE, for G4-era Macs), the PCI bus, the Mac I/O chip (AppleKeyLargo), its ATA controller (KeyLargoATA), the disk on it (IOATAFamily's nub), the disk driver (`AppleATADiskDriver`, the class of Leopard's IOATABlockStorage; Panther's, which the image holds, is `IOATABlockStorageDriver`), the block layer and partition map (IOStorageFamily), and partition 2. The iMac's chain has the same shape with other drivers:

```mermaid
flowchart TD
    pe["AppleMacRISC4PE: the G5 platform"] --> ht["AppleMacRiscHT, IOPCI2PCIBridge: HyperTransport and PCI bridges"]
    ht --> sata["AppleK2SATARoot, AppleK2SATA: the SATA controller"]
    sata --> ata["IOATAFamily: the ATA disk's nub"]
    ata --> blk["IOATABlockStorage: the disk driver"]
    blk --> sto["IOStorageFamily: block device, Apple partition map"]
    sto --> vol["disk0s4: the HFS+ volume Darwin9"]
```

Every link must be a driver that loads, or the kernel waits forever with `Still waiting for root device`.

## The root disk's drivers

### IOATAFamily's plug-ins

QEMU's root-disk chain and its neighbours, such as AppleMPIC, the interrupt controller, and AppleCore99NVRAM, are 13 driver projects, most of which build in seconds.

Apple's `IOATAFamily.kext` carries three other drivers inside it as plug-ins, IOATABlockStorage among them; ours, built from IOATAFamily's own project, carries none, since other projects build them. An image that holds our IOATAFamily without them has no disk driver: the boot stops at `Still waiting for root device`, after `extension "com.apple.iokit.IOATAPIProtocolTransport" cannot be found`. On the image, IOATABlockStorage is Panther's ([below](#panthers-disk-driver-for-leopard-d40)), and IOATAPIProtocolTransport needs IOSCSIArchitectureModelFamily, whose Leopard source is unpublished, so the image holds Panther's family ([Disks, CDs and file systems](disks.md)).

### The iMac's own drivers

The iMac needs drivers QEMU never loads: AppleK2SATARoot and AppleK2SATA for its SATA controller, AppleMacRISC4PE for the G5 platform, AppleFlashNVRAM, AppleI2C and IOGraphics.

IOGraphics stays out of the driver cache, as it does from Leopard's: its `OSBundleRequired` is `Safe Boot`, which `kextcache -l` leaves out, and a single-user shell keeps the firmware's framebuffer, the plain screen memory Open Firmware sets up, which the console writes into ([the boot chain](../background/boot-chain.md#which-kexts-bootx-loads)). In a multi-user boot, IOGraphics' IONDRVSupport runs the display driver that the GPU's firmware brings along, an NDRV, which sets the screen up and lets the kernel draw the console into the GPU's memory ([Heat](heat.md#the-gpu-and-its-screen)).

## The platform driver

AppleMacRISC4PE is the platform driver of G5 Macs ([PowerPC Macs](../background/powerpc-macs.md#platform-drivers)). Among other things it drives the U3 or U4 north bridge, the chip that joins the processor to memory and I/O, through registers, each at a fixed offset from the chip's base address ([Hardware and boot basics](../background/hardware-basics.md)). Its source names them by constants, such as `kU4APIExceptionRegister`, and the published source lacks 66 of them ([D39](#register-offsets-the-published-source-lacks-d39)). On the iMac, it turns on the U4's DART, the north bridge's table that translates the addresses devices use for DMA.

## USB and the keyboard

QEMU's `mac99`, as boot-qemu starts it, has no ADB keyboard; its keyboard is a USB device. USB has a host controller, the chip that runs the bus, here an OHCI, the USB 1.1 kind; drivers for each device class sit behind it. A keyboard is a HID, a human interface device, whose reports IOHIDFamily turns into key presses for the console. IOUSBFamily and IOHIDFamily take six deviations between them ([D30](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d30) to [D35](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d35)), one of them a story [below](#a-declaration-removed-by-apples-source-export-d35). USB disks are in [Disks, CDs and file systems](disks.md).

## The console's keys

### Keys without a window server

On Leopard, IOHIDSystem, the kernel's hub for keyboards and mice, posts every key as an event to WindowServer, Leopard's closed window server. When no program reads those events, IOHIDSystem takes on the console's duties instead and hands each character to the kernel's console with `cons_cinput`: that is how getty reads a login name on the image.

### The display wrangler

IODisplayWrangler, in IOGraphics, decides when the displays dim and sleep. An idle timer lowers its power state one step at a time while no key is pressed and no mouse moves, and any input, which IOHIDSystem reports by calling its `activityTickle`, raises it back. Its states 3 and 4 carry `IOPMDeviceUsable`; below them, the displays count as off. IOHIDSystem follows the wrangler's state and, while the displays are off, swallows the key that wakes them (IOHIDFamily 258.14, `IOHIDSystem/IOHIDSystem.cpp`):

```c
if ( ! (displayState & IOPMDeviceUsable) ) {	// display is off, consume the keystroke
    if ( eventType == NX_KEYDOWN ) {
        return;
    } else if ( eventType == NX_KEYUP ) {
        TICKLE_DISPLAY;
        return;
    }
}
```

The key-up tickles the wrangler, so the first key wakes the screen and the next ones type. In IOGraphics 305.14, though, the wrangler's `start` sets a 30-minute dimming time, which runs its idle timer from boot, and `activityTickle` ignores every tickle until a window server opens a framebuffer and calls `serverStart` (`IOGraphicsFamily/IODisplayWrangler.cpp`):

```c
if (!fOpen)
	return (true);
```

On an image with no window server, nothing ever counts as activity. The timer lowers the wrangler a step every 15 minutes, and once it is below `IOPMDeviceUsable`, IOHIDSystem drops every key-down, and the key-ups cannot raise it again. The screen stays lit, as no driver of the image turns it off, so the console looks frozen. [D116](#a-fix-from-mac-os-x-106-d116) keeps the wrangler at its usable state.

## How it is built

darwinbuild builds each driver from its project, in the versions of Leopard's 9L30 build list ([Sources and Roots](../method/sources-and-roots.md)): among them AppleMacRISC4PE 204.0.9, IOUSBFamily 349.4.3, IOHIDFamily 258.14 and IOGraphics 305.14. IOATABlockStorage is an exception, Panther's 130.3.1 ([D40](#panthers-disk-driver-for-leopard-d40)), and so is the SCSI family, Panther's 139.0.2 ([Disks, CDs and file systems](disks.md)). [hardware/powermac12-1.md](https://github.com/nyg/PowerDarwin/blob/master/hardware/powermac12-1.md) maps the drivers an iMac G5 loads to 9L30 projects.

Three of them need another project's Root installed before them, for its headers: AppleGPIO needs IOI2CFamily's ([D29](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d29)), IOHIDFamily needs PowerManagement's ([D31](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d31)), and IOGraphics needs AppleI2C's ([D38](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d38)). IOI2CFamily and AppleI2C are built before the drivers that need them; PowerManagement is not built for the image, and darwinbuild installs its Root only to build IOHIDFamily. IOATABlockStorage's own headers are built before the kext ([D40](#panthers-disk-driver-for-leopard-d40)).

### Compared with Leopard's

AppleK2SATARoot, AppleK2SATA, AppleFlashNVRAM, AppleI2C and IOGraphics import and export the same symbols as Apple's, except IOGraphics' IONDRVSupport, which imports one symbol fewer and lacks the 37 exports of two classes for old ATI cards that are not in the published source. AppleMacRISC4PE and IOATABlockStorage differ more, as their stories below tell ([How testing is done](../method/testing.md#comparing-with-leopards-binaries)).

## What differs from Apple's

### Register offsets the published source lacks (D39)

Built from the published source, AppleMacRISC4PE stops at once:

```text
MacRISC4PE.cpp:183: error: 'kUniNRevision3_2_1' was not declared in this scope
```

and 68 other undeclared names in `MacRISC4PE.cpp`, `MacRISC4CPU.cpp` and `U3.cpp`: 66 register offsets, bit masks, shifts and version tests, and three local variables of `U3.cpp`, `syndromes`, `upperSyndrome` and `lowerSyndrome`, assigned but never declared. No header of the published source defines the constants. 15 are in the `U3.h` of AppleMacRISC4PE 101.2.3, from Mac OS X 10.2.7, whose later versions dropped them, and 2 are in AppleMacRISC2PE's `UniN.h`. The other 49 are mostly for ECC, the memory's error correction, and for the DART. Linux defines 13 of them with the same values in `cpc925_edac.c`, its driver for IBM's CPC925, which Apple calls the U3, and its `dart.h` has the DART's exception register of each bridge. The published source lacks them, as it lacks a declaration of IOUSBFamily ([D35](#a-declaration-removed-by-apples-source-export-d35), below).

[D39](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d39)'s [patch](https://github.com/nyg/PowerDarwin/blob/master/patches/AppleMacRISC4PE-204.0.9/0001-define-u3-and-u4-registers.patch) adds all 66 to `U3.h` and declares the three locals.

The 15 values that 101.2.3's `U3.h` defines are the same in the patch, and so is `kUniNSave` from `UniN.h`; `kUniNVSPSoftReset` is `0x10`, where `UniN.h`, written for the older UniNorth bridges, has `0x170`. Where the code only uses some bits together, the patch orders them as the matching exception bits.

With the patch, the kext built in 10 seconds, and it was compared with Apple's function by function ([How testing is done](../method/testing.md#comparing-with-leopards-binaries)). 116 of its 123 functions are the same, and 2 more differ only in the line number a `panic` message quotes. The other 5 are shorter than Apple's, because the published source leaves parts of them out: the model name passed to the kernel for panic logs, and steps taken only on a U3, on a U3 Heavy, or before sleep on a PCI-X bridge. The iMac has a U4, and a HyperTransport bridge that is not PCI-X, so only the model name in panic logs applies to it.

### Panther's disk driver for Leopard (D40)

IOATABlockStorage is the driver that turns block reads and writes into ATA commands for a hard disk: the `AppleATADiskDriver` in QEMU's chain. Leopard's version, 200.1.8, was never published. Apple's GitHub and the archived opensource.apple.com both stop at 130.3.1, from Mac OS X 10.3 Panther.

[D40](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d40) builds Panther's 130.3.1 in its place, staged with `scripts/stage-sources <host> IOATABlockStorage=130.3.1` and built with `darwinbuild IOATABlockStorage 130.3.1`; the build list, which names the project as binary-only, gains a kext's dependencies. Two headers get in the way. Its `ATASMARTLib` plug-in includes `IOATAStorageDefines.h` from IOKit.framework, where nothing installs it:

```text
UserClientLib/ATASMARTLib.h:39:52: error: IOKit/storage/ata/IOATAStorageDefines.h: No such file or directory
```

and with only that fixed, the kext finds Leopard's copy of the same header in Kernel.framework, the folder of headers for code that runs in the kernel, placed there from the SDK for IOATAPIProtocolTransport ([D36](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d36)), which lacks a type Panther's code uses:

```text
IOATABlockStorageDriver.h:159: error: 'IOATAPowerState' does not name a type
```

So 130.3.1's headers are built first and copied into the build environment, as IOBDStorageFamily's are for diskdev_cmds ([D18](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d18)). IOATAPIProtocolTransport, rebuilt against Panther's header, compiles to the same code.

The result is plainly Panther's: `IOATABlockStorage.kext` version 1.3.0 with the driver class `IOATABlockStorageDriver`, where Apple's 2.0.6 has `AppleATADiskDriver`; 468 imported symbols against 522, 215 exported against 337, 40,316 bytes of `ppc` code against 70,280; and Panther's `ATASMARTLib.plugin` inside. It declares no kernel dependency in its `OSBundleLibraries`, the list of kernel interfaces a kext needs, which Leopard's loader accepts with a notice at every boot:

```text
Extension "com.apple.iokit.IOATABlockStorage" has no explicit kernel dependency; using version 6.0.
```

### A declaration removed by Apple's source export (D35)

Without D35, IOUSBFamily's build stops at:

```text
IOUSBWorkLoop.cpp:62: error: 'fLockGroup' was not declared in this scope
```

`IOUSBWorkLoop::free` releases a lock group, `fLockGroup`, if it has one. The published `IOUSBWorkLoop.h` never declares it. Leopard's own copy of the header, in its Kernel.framework, does, inside a block marked `#ifndef __OPEN_SOURCE__`: the export that made the published source removed that block, but not the code in `IOUSBWorkLoop.cpp` that uses it. IOUSBFamily 378.4.3, a later release, has the same gap, so there is no later fix to backport.

[D35](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d35)'s [patch](https://github.com/nyg/PowerDarwin/blob/master/patches/IOUSBFamily-349.4.3/0003-declare-workloop-lock-group.patch) adds the one line, `lck_grp_t * fLockGroup;`, where Apple's header has it. Nothing in the published source ever sets it, and IOKit zeroes every object when it allocates it (`OSObject::operator new` in xnu calls `bzero`), so `free` finds it empty and does nothing.

### A fix from Mac OS X 10.6 (D116)

IOGraphics 330, in Mac OS X 10.6, removes the 30-minute default from `start` and starts the idle timer in `serverStart`, if a dimming time has been set by then. Apple's later fix exists, so rule 2 takes it before a new patch ([The rules](../method/rules.md#rule-2-the-smallest-fix-in-this-order)): [D116](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d116)'s [patch](https://github.com/nyg/PowerDarwin/blob/master/patches/IOGraphics-305.14/0001-no-dimming-before-window-server.patch) backports those two changes. The power-management root domain passes a dimming time on to the wrangler only once one has been set through it, and nothing on the image sets one, so the wrangler stays at state 4 and the console keeps its keys.

### The smaller ones

- [D22](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d22): Apple published IOKitUser with 24 empty files, the closed HID event system among them; MIG rejects an empty interface file, so the patch leaves it out.
- [D29](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d29): AppleGPIO includes IOI2CFamily's private headers, so the build list makes IOI2CFamily one of its dependencies.
- [D30](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d30): Kernel.framework's `TargetConditionals.h` becomes the symlink CarbonHeaders' Makefile installs, which the 9G55 Root lacks.
- [D31](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d31): IOHIDFamily needs a UPS header that PowerManagement installs only in a full build, so PowerManagement becomes a build dependency.
- [D32](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d32): IOHIDFamily is built without `hidd`, the daemon of the HID event system that Apple published as empty files ([D22](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d22)).
- [D33](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d33): three IOUSBFamily headers never close their include guards (`unterminated #ifndef`); the final `#endif` is added, as IOUSBFamily 378.4.3 does.
- [D34](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d34): IOUSBFamily is built without USB Prober, a Cocoa developer app on the closed Foundation.
- [D38](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d38): IOGraphics includes AppleI2C's `PPCI2CInterface.h`, which AppleI2C installs only in a full build, so AppleI2C becomes a build dependency.

## How it is proved

### In QEMU

The image booted QEMU to the single-user shell, its root disk reached through our `IOATABlockStorageDriver`. The keyboard typed through our AppleUSBOHCI, IOUSBHIDDriver and IOHIDFamily. With the iMac's own drivers on the image too, QEMU booted to the same shell.

### On the iMac

The image was restored with `asr` onto `Darwin9`, a 2.1 GB partition of the internal disk, and started from Open Firmware's prompt with `setenv boot-args -v -s` and `boot sata/k2-sata@0/@0:4,\\:tbxi`: partition 4 of the SATA disk, and the file of type `tbxi` in its blessed folder ([the boot chain](../background/boot-chain.md#device-paths)). Our BootX loaded our kernel and driver cache, and the iMac reached the single-user shell (`BSD root: disk0s4`), its disk reached through our AppleMacRISC4PE, AppleMacRiscHT, IOPCI2PCIBridge, AppleK2SATARoot and AppleK2SATA, and through our `IOATABlockStorageDriver` after its notice about its kernel dependency.

In a boot with Leopard's IOATABlockStorage still on the image, our AppleKauaiATA, the optical drive's bus, started (`AppleKauaiATA shasta-ata features enabled`), and AppleMacRISC4PE turned on the U4's DART (`DART enabled`).

### The console's keys on the iMac

On the iMac, an image without D116, installed with `install-image` and left at its `login:` prompt for an hour and a half, then took no keys. Over SSH, every daemon was running, and the keyboard's drivers were all attached: `USB Keyboard`, IOUSBHIDDriver, IOHIDEventDriver, IOHIDKeyboard and IOHIDSystem. A line written to `/dev/console` appeared on the screen, and characters pushed into the console's input with the `TIOCSTI` ioctl reached getty, which ran `login -p1 root`. The wrangler was at `CurrentPowerState=0`. Setting the dimming time to 0 through `IOPMSetAggressiveness`, which makes the wrangler raise itself to state 4, brought the keys back at once.

IOGraphics was built with D116's patch, and `make-test-image` and `install-image` put it on the iMac. Left alone after boot, with no key pressed, the wrangler was at `CurrentPowerState=4` after 19 minutes and again after 45, where without the patch it would have been at 3 and then at 1, and `system.log` held only the lines that a clean boot leaves ([launchd, startup and the system log](startup.md#what-is-left-in-the-system-log)).

## What is missing

- No driver for the GPU itself: the screen comes from the firmware's display driver, with no acceleration ([Heat](heat.md#the-gpu-and-its-screen)).
- AppleMacRISC4PE lacks the parts that the published source leaves out; on the iMac, panic logs lack the model name.
- IOATABlockStorage is Panther's, a smaller driver than Leopard's 2.0.6, and its notice stays in every boot log ([launchd, startup and the system log](startup.md)).
- IOKit has no HID event system ([D22](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d22)), and IOHIDFamily no `hidd` ([D32](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d32)).
- In QEMU, a CD on the root disk's bus lost the root disk, which was not investigated ([Disks, CDs and file systems](disks.md#what-is-missing)).

## Where to look

- DEVIATIONS.md: [D22](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d22), [D29](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d29) to [D35](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d35), [D38](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d38) to [D40](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d40), and [D116](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d116).
- [patches/AppleMacRISC4PE-204.0.9/](https://github.com/nyg/PowerDarwin/blob/master/patches/AppleMacRISC4PE-204.0.9/), [patches/IOUSBFamily-349.4.3/](https://github.com/nyg/PowerDarwin/blob/master/patches/IOUSBFamily-349.4.3/), [patches/IOHIDFamily-258.14/](https://github.com/nyg/PowerDarwin/blob/master/patches/IOHIDFamily-258.14/), [patches/IOGraphics-305.14/](https://github.com/nyg/PowerDarwin/blob/master/patches/IOGraphics-305.14/).
- [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image), [scripts/stage-sources](https://github.com/nyg/PowerDarwin/blob/master/scripts/stage-sources), [manifest/plists/9A581.plist](https://github.com/nyg/PowerDarwin/blob/master/manifest/plists/9A581.plist).
- [reference/qemu-userland-test/](https://github.com/nyg/PowerDarwin/blob/master/reference/qemu-userland-test/): `our-drivers.png` and `usb-hid-drivers.png`.
- [hardware/powermac12-1.md](https://github.com/nyg/PowerDarwin/blob/master/hardware/powermac12-1.md): the drivers an iMac G5 loads, mapped to 9L30 projects.
- In AppleMacRISC4PE-204.0.9: `U3.cpp` (`sHandleChipFault`, `readUniNReg`) and `MacRISC4PE.cpp`. In IOUSBFamily-349.4.3: `IOUSBWorkLoop.cpp`. In xnu-1228.15.4: `libkern/c++/OSObject.cpp` (`operator new`).
- In IOGraphics-305.14: `IOGraphicsFamily/IODisplayWrangler.cpp` (`start`, `serverStart`, `activityTickle`). In IOHIDFamily-258.14: `IOHIDSystem/IOHIDSystem.cpp` (`keyboardEvent`).
