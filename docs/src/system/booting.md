# Booting: the kernel, BootX and the startup disk

## What you will learn

- What our kernel, BootX and driver tools are, and how each compares with Leopard's binaries.
- How BootCache reads a boot's blocks ahead, and what it does over the first boots after a restore.
- What `bless` does, and why it cannot make a USB key the startup disk.
- How an iMac G5 (`PowerMac12,1`) starts the image from a USB key: what its firmware reads, and how the kernel finds the root volume on the key by its UUID.
- How QEMU's `mac99` tests a USB root disk, and why its USB controller needs an interrupt of its own.

## What works

[The boot chain](../background/boot-chain.md) explains, in general, how Open Firmware starts BootX, how BootX loads the kernel and the driver cache, and how the kernel finds its root disk and starts launchd. On the image, every link of that chain after the firmware is ours: our BootX loads our kernel and a driver cache made by our kextcache, and the kernel reaches the root volume through our drivers ([Drivers](drivers.md)).

In QEMU, OpenBIOS starts our BootX from the image on an IDE disk. On the iMac, Open Firmware starts it from a partition of the internal disk, or from a USB key at Open Firmware's prompt, and the key starts the same system as the internal disk. Our `bless` makes a volume the startup disk. BootCache records each boot and reads the next one's blocks ahead. In QEMU, the kernel also mounts a USB disk as its root volume, with BootX loaded from an IDE disk.

## The kernel and the driver tools

### xnu

xnu is Darwin's kernel: Mach for tasks, threads and memory, a BSD layer for processes, files and sockets, and IOKit for drivers ([What Darwin is](../background/what-darwin-is.md)). Its build makes `mach_kernel`, the file BootX loads, and `System.kext`, a bundle that tells the driver loader which interfaces the kernel exports. Drivers are separate kexts, loaded from the driver cache.

### kext_tools and the driver cache

kext_tools makes `kextcache`, `kextd`, `kextload`, `kextstat` and the other driver tools. The driver cache, `Extensions.mkext`, is one file holding every kext needed to reach the root disk, which BootX loads with the kernel ([the boot chain](../background/boot-chain.md#kexts-and-the-driver-cache)). [make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image) makes the image's driver cache with our kextcache ([Making the image](../method/making-the-image.md#the-driver-cache)).

## BootX

BootX is the boot loader that Open Firmware starts: it reads the kernel and the driver cache from the HFS+ volume and jumps into the kernel ([the boot chain](../background/boot-chain.md#bootx)). make-test-image copies the BootX Root into the image, and `bless --bootinfo` copies `bootx.bootinfo` into the blessed folder as `BootX`, with type `tbxi` and creator `chrp`, by which Open Firmware finds it ([Making the image](../method/making-the-image.md#blessing)).

## BootCache

A boot reads many small pieces of the disk, spread all over it. BootCache records which blocks a boot reads, in a playlist, `/var/db/BootCache.playlist`. At the next boot it reads those blocks ahead, in large reads in disk order, into memory, so that the boot's own reads find them there. It is a kext, `BootCache.kext`, and a tool, `BootCacheControl`, which launchctl itself runs three times during startup, with `start`, `tag` and `stop`, as on Leopard (launchd-258.25, `launchctl.c`, `do_BootCache_magic`). The playlist is written when launchctl stops it, 60 seconds after boot.

Over the first boots after a restore, it behaves as on any new system, as the boots in [How it is proved](#bootcache-on-the-imac) show.

## bless and the startup disk

`bless` makes a volume the startup disk by setting Open Firmware's `boot-device` ([the boot chain](../background/boot-chain.md#device-paths)). bless 63.2's `--setOF` builds the device path from the kernel's device-tree plane. Its source also carries 68k boot blocks as a prebuilt binary, which rule 5 keeps off the image ([The rules](../method/rules.md#rule-5-open-source-only-in-the-image)).

## Starting from a USB key

### Two readers of one key

A boot from any disk has two halves ([the boot chain](../background/boot-chain.md)). In the first, Open Firmware reads the disk with its own drivers: it finds the partition, reads the volume's blessed folder and starts BootX, which reads the kernel and the driver cache through the same firmware. In the second, the kernel runs its own drivers, finds the root volume and mounts it; the firmware is no longer used.

For the internal disk, Open Firmware's SATA driver reads the first half, and our AppleK2SATA and IOATABlockStorage the second ([Drivers](drivers.md)). For a USB key, both change. Open Firmware reaches the key through its own USB driver, and the kernel through its USB stack ([Disks, CDs and file systems](disks.md)):

```mermaid
sequenceDiagram
    participant OF as Open Firmware
    participant B as BootX
    participant K as kernel
    participant U as USB drivers
    participant L as launchd
    OF->>OF: finds the key on its OHCI controller and names it ud
    OF->>B: starts the tbxi file of partition 2's blessed folder
    B->>K: loads mach_kernel and Extensions.mkext from the key
    B->>K: the volume's UUID, as boot-uuid in /chosen
    K->>U: EHCI, IOUSBMassStorageClass, the SCSI family
    U->>K: the key's partitions as disks
    K->>K: mounts the volume with that UUID as the root volume
    K->>L: starts process 1
```

### The firmware's half

The iMac's boot ROM is version 5.2.6f1. Its USB ports hang off one NEC chip with three PCI functions on the bridge `pci@2`: two OHCI controllers for USB 1.1, `usb@b` and `usb@b,1`, and an EHCI controller for USB 2.0, `usb@b,2`. Open Firmware drives the OHCI ones. At power-on it looks for USB mass-storage devices and gives the first one it finds a device alias, `ud`; with a key in one of the iMac's ports, `devalias ud` prints `/ht@0,f2000000/pci@2/usb@b/disk@2`.

The image has an Apple Partition Map, whose first partition is the map itself and whose second is the HFS+ volume ([Making the image](../method/making-the-image.md#the-disk-image)). So the key boots with the device path `ud:2,\\:tbxi`, the file of type `tbxi` in the blessed folder of partition 2 of the USB disk, the same form as the internal disk's path. At Open Firmware's prompt, which Command-Option-O-F held at power-on opens:

```
0 > boot ud:2,\\:tbxi
```

BootX then reads the kernel and the driver cache through the firmware, at USB 1.1's speed, and writes into the device tree's `/chosen` node the path it came from, as `bootpath`, and the volume's UUID, as `boot-uuid`.

The Startup Manager, which Option held at power-on opens, does not list the key: it shows the iMac's internal volumes only. Owners of other USB 2.0 PowerPC Macs, G5s among them, report the same menu without their keys; only the prompt reaches one. bless cannot make the key the startup disk either: bless 63.2's `--setOF` builds the device path from the kernel's device-tree plane, and the kernel places no USB disk there, as `ioreg -p IODeviceTree` shows on Leopard.

### Finding the root volume

BootX 81 takes the root volume's UUID from `Root UUID` in `com.apple.Boot.plist`, and with none there, which is the image's case, from the volume it booted from; it writes it into `/chosen` as `boot-uuid`. xnu 1228.15.4's `IOFindBSDRoot` prefers `boot-uuid` to any other way of naming the root, logs `rooting via boot-uuid from /chosen`, and waits for a resource named `boot-uuid-media` ([the boot chain](../background/boot-chain.md#the-root-device)). AppleFileSystemDriver 12 publishes that resource for the first disk whose HFS+ volume has that UUID. The kernel names the disk it found, logs `Got boot device` with its path, then `BSD root` with its BSD name, and mounts it.

A volume's UUID is computed from two words of its volume header, which a byte-for-byte copy keeps and `asr` replaces. A key written from the image and a partition that `install-image` restored from it have different UUIDs, while two keys written from it have the same, and with both plugged in, either could become the root.

### The drivers on the key's path

`make-test-image` builds the driver cache with `kextcache -l`, which takes every kext whose `OSBundleRequired` is `Root`, `Console` or `Local-Root` ([the boot chain](../background/boot-chain.md#which-kexts-bootx-loads)). Every kext on the way from the PCI bus to the key's volume is `Root` or `Local-Root`:

| `OSBundleRequired` | Kexts |
|---|---|
| `Root` | IOPCIFamily, AppleMacRiscPCI, IOUSBFamily with AppleUSBEHCI, AppleUSBOHCI, AppleUSBHub and IOUSBCompositeDriver |
| `Local-Root` | IOUSBMassStorageClass, IOSCSIArchitectureModelFamily with IOSCSIBlockCommandsDevice, IOStorageFamily, AppleFileSystemDriver |

So the driver cache that boots the internal disk also holds the drivers for the key, and the kernel finds it without waiting. A missing driver would show as `Still waiting for root device`, logged every 60 seconds ([the boot chain](../background/boot-chain.md#the-root-device)).

## How it is built

darwinbuild builds each project on the build machine, inside a BuildRoot filled with the Roots of its dependencies ([darwinbuild](../method/darwinbuild.md)). The comparisons below are with Leopard's own binaries ([How testing is done](../method/testing.md#comparing-with-leopards-binaries), [Binaries compared with Leopard's](../reference/binaries.md)).

xnu 1228.15.4 is built for `ppc` alone ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)). Built as Apple's build list asks, as a [fat binary](../method/darwinbuild.md), one file with one copy, or slice, per architecture, here `i386` and `ppc`, it took 22.5 minutes and made a `mach_kernel` of 10,354,156 bytes, against 10,367,028 for Apple's. Leopard's announces itself as `Darwin Kernel Version 9.8.0: Wed Jul 15 16:57:01 PDT 2009; root:xnu-1228.15.4~1/RELEASE_PPC` ([the boot chain](../background/boot-chain.md#mach-then-iokit)); ours gives the date of its own build, in UTC, and its line ends `UTC 2026; root:xnu-1228.15.4.obj/RELEASE_PPC` ([darwinbuild and the build machine](../method/darwinbuild.md#what-a-build-records)).

kext_tools 117.4 makes the driver tools. Tried under Leopard, our `kextstat` printed the same 99 lines as Apple's, and our `kextcache -a ppc -l -m` made a cache of 168 kexts byte-identical to Apple's, 6,140,776 bytes.

BootX 81 built in 17 seconds. Its `bootx.bootinfo` and `bootx.xcoff` are each the size of Leopard's, with an identical bootinfo header. Of the XCOFF program's 43,061 words, 600 differ: 583 loads, stores and additions with other stack-frame offsets, 10 words of the Mach-O load commands that BootX carries in its text, 3 data pointers 4 or 8 bytes later, and the 4 of its UUID.

BootCache 43.12 built in 20 seconds. `BootCache.kext` and `BootCacheControl` have the same sizes as in Apple's 9J61 Root, and their `ppc` code is the same as that of Leopard's copies.

bless 63.2 builds with [D91](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d91), below.

## What differs from Apple's

These deviations leave out closed parts that the tools link or call ([Kinds of deviation](../synthesis/kinds-of-deviation.md)):

- [D27](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d27): kextcache no longer links the closed ApplicationServices, from which it uses nothing.
- [D28](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d28): kextd no longer watches AppleRAID sets, which it did through `CFNotificationCenter` ([a worked example](../synthesis/kinds-of-deviation.md#worked-example-compiling-out-what-the-header-lacks-d28)).
- [D91](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d91): bless's link names two closed frameworks it never calls, and stops with `ld: framework not found ApplicationServices`; D91 removes them from the link.

## How it is proved

### In QEMU

QEMU's OpenBIOS loaded our BootX, which loaded our kernel and driver cache, and the image booted to the single-user shell. There, `uname -a`, `ls /`, `/sbin/fsck -fy`, `/sbin/mount -uw /` and `mount` worked. In a multi-user boot, BootCache recorded the boot and wrote its playlist.

### On the iMac: the internal disk

On the iMac, started from Open Firmware's prompt, our BootX loaded our kernel and driver cache from the image's partition of the internal disk, and the kernel reached its root volume through our drivers ([Drivers](drivers.md#on-the-imac)). Our `bless --mount / --setOF` set `boot-device` to `sata/k2-sata@0/@0:4,\\:tbxi`, and `reboot` started Darwin 9 without the Startup Manager; `bless --mount /Volumes/Leopard --setOF` and `reboot` went back ([Disks, CDs and file systems](disks.md#how-it-is-proved)).

### BootCache on the iMac

Three boots of the iMac after one restore went as on any new system:

| Boot | What BootCache did |
|---|---|
| First | No playlist yet: `could not open /var/db/BootCache.playlist: No such file or directory` and `could not unlink playlist /var/db/BootCache.playlist: Unknown error: -1`; it records the boot and writes the playlist. |
| Second | It plays the first boot's playlist back, then stops with the kernel's `BootCache: hit rate below threshold (195 hits on 501 lookups)` and goes on recording. Its playlist comes from the first boot, which also built dyld's shared cache and kextd's personality cache. |
| Third | 421 reads ahead; 97.7 % of the looked-up extents (runs of contiguous blocks) and 95.3 % of the requested blocks found in its cache. Root was logged in over SSH 18 seconds after boot. |

The second boot of another restore stopped in the same way, at 182 hits on 501 lookups.

### A USB root disk in QEMU

OpenBIOS, the firmware of QEMU's `mac99`, cannot read a USB disk: it logs `annot manage 'EHCI USB controller' PCI device type 'usb'` and skips the controller. So QEMU cannot test the firmware's half, and tests the kernel's half with BootX loaded from an IDE disk. That disk is a copy of the release image whose volume UUID was changed, so that it cannot be taken for the root, and whose `com.apple.Boot.plist` names the USB disk's volume as `Root UUID`. The USB disk is the release image as published, on the EHCI controller that [scripts/boot-qemu](https://github.com/nyg/PowerDarwin/blob/master/scripts/boot-qemu) adds when given a fourth argument:

```sh
scripts/boot-qemu ide.img "-v -s" "" usb.img
```

In single-user mode, the kernel logged `rooting via boot-uuid from /chosen` with the USB volume's UUID, `Got boot device` with a path through AppleUSBEHCI, IOUSBMassStorageClass and `QEMU USB HARDDRIVE`, then `BSD root: disk1s2`, and the shell came up about 25 seconds after QEMU started.

In `mac99`, a PCI device's interrupt depends on its slot and pin. In the slot after the sungem Ethernet card's, the EHCI controller shares its interrupt with that card, and a multi-user boot stops about 30 seconds after the kernel starts, with AppleUSBEHCI's `Found a transaction past the completion deadline on bus 0x10, timing out!`. QEMU's trace showed that the transfer had completed on its side, and that the guest never saw it end; the same boot with no network card reached the console's prompt. So `boot-qemu` puts the controller in slot `0x11`, with an interrupt of its own. With it, the multi-user boot from the USB disk reached the console's prompt with the network card in, SSH answered 2 minutes after QEMU started, `mount` showed `/` on `disk1s2`, and `system.log` held the same lines as a boot of the same image from the IDE disk, but for the boot device. On the iMac, the three USB controllers share one interrupt and the Ethernet chip has its own, so this sharing has no counterpart there.

### A USB key on the iMac

The release `9L30-1`'s image, unpacked, was written to a 16 GB USB 2.0 key with `dd` on a current Mac, in place of the GUID partition map that the key had held. On the iMac, a USB DVD drive was unplugged, so that the key was the only USB disk, and the key went into one of the iMac's own USB ports.

Held at power-on, Option showed the Startup Manager with the internal disk's three volumes and not the key. Command-Option-O-F opened Open Firmware's prompt, where `devalias ud` printed `/ht@0,f2000000/pci@2/usb@b/disk@2` and `boot ud:2,\\:tbxi` started the image. Its first boot asked for root's password on the console, made the SSH host keys and turned SSH on, and root logged in at the console's `login:` prompt.

Over SSH, everything on the way came from the key:

| Check | Result |
|---|---|
| `/chosen` `bootpath` | `/ht@0,f2000000/pci@2/usb@b/disk@2:2,\\:tbxi`, the key, through the firmware's OHCI controller |
| `/chosen` `boot-uuid` | the UUID of the release image's volume |
| kernel log | `rooting via boot-uuid from /chosen`, then `Got boot device = …/usb@B,2/AppleUSBEHCI/Mass Storage@4b300000/…/Generic Flash Disk Media/IOApplePartitionScheme/disk image@2` and `BSD root: disk1s2` |
| `mount` | `/dev/disk1s2 on / (hfs, local, journaled)` |

The internal disk's three volumes, `disk0s3` to `disk0s5`, were mounted under `/Volumes` after the boot, as DiskArbitration mounts every disk it finds ([Disks, CDs and file systems](disks.md)); none of them took part in the boot. The kernel drives the key through the EHCI controller at USB 2.0's high speed, where the firmware used OHCI: `dd` read 64 MB from the key at 14.1 MB/s.

The rest was the system that the internal disk starts. `en0` came up at 1000baseT, full duplex, and took its address by DHCP; SSH logins worked; ntpd set the clock from its server; 66 kexts were loaded. `system.log` held 54 lines, which differ from a boot of the same image from the internal disk in two: DirectoryService started twice, since the first boot restarts it after writing root's password, and OpenFWOHCI logged `PHY register 5 read timed out` in place of its line naming the FireWire PHY, though the FireWire controller and its local node still attached ([FireWire](firewire.md)). `reboot` restarted the iMac into Leopard, its startup disk, which the boot from the key had not changed.

## What is missing

- The Startup Manager does not list the key, so it starts only from Open Firmware's prompt. Whether `setenv boot-device ud:2,\\:tbxi` makes it the startup disk is not tried.
- Only the iMac has started from a key. Other PowerPC Macs' firmware may name USB disks differently, or not read them at all.
- The key was written with `dd` on macOS; the `dd` command for Linux in README.md, and `install-image --disk=` onto a key, are not tried.
- OpenFWOHCI's timeout on PHY register 5 was seen once, at the boot from the key, and not followed up ([FireWire](firewire.md)).
- The kernel's objects carry no CTF data, the compact type descriptions DTrace reads, since `ctfconvert`, from the dtrace project, is not in the build environment; no `.dSYM` debug bundle is made either ([D7](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d7)).
- In QEMU, after `/sbin/mount -uw /` and a write, `/sbin/mount -ur /` hung; this was not investigated.

## Where to look

- DEVIATIONS.md: [D7](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d7), [D27](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d27), [D28](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d28) and [D91](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d91).
- [patches/kext_tools-117.4/](https://github.com/nyg/PowerDarwin/blob/master/patches/kext_tools-117.4/), [patches/bless-63.2/](https://github.com/nyg/PowerDarwin/blob/master/patches/bless-63.2/).
- [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image): the driver cache and the blessing.
- [scripts/boot-qemu](https://github.com/nyg/PowerDarwin/blob/master/scripts/boot-qemu): the USB disk, on an EHCI controller in slot `0x11`.
- README.md: "Install it", for writing the key and starting from it.
- In BootX 81: `bootx.tproj/sl.subproj/main.c`, which sets `boot-uuid`.
- In xnu 1228.15.4: `iokit/bsddev/IOKitBSDInit.cpp`, `IOFindBSDRoot` and `boot-uuid-media`.
- In AppleFileSystemDriver 12: `AppleFileSystemDriver.cpp`, which computes a volume's UUID and publishes `boot-uuid-media`.
- In kext_tools 117.4: `kextcache.8`, for `-l`. In IOUSBMassStorageClass 208.0.1: `OSBundleRequired` in its project file.
- In launchd 258.25: `launchd/src/launchctl.c` (`do_BootCache_magic`).
- In bless 63.2: `libbless/OpenFirmware/BLGetOpenFirmwareBootDevice.c`, which builds the device path that `--setOF` writes.
