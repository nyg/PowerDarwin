# Disks, CDs and file systems

## What you will learn

- How a disk travels from its controller to a folder in `/Volumes`: the transport drivers, the SCSI family in their middle, and DiskArbitration at the end.
- Why Panther's SCSI family stands in for Leopard's unpublished one, and how its fit with Leopard's drivers was checked.
- How DiskArbitration recognises and mounts a volume, and why it mounts nothing removable on a system without loginwindow unless a setting lifts that wait.
- Which file systems the image reads, and why a disc with only a UDF volume is ejected.
- Which tools read and write the three kinds of partition map.
- How disks, CDs and DVDs were tested in QEMU's `mac99` and on an iMac G5 (`PowerMac12,1`).

## What works

On the iMac, DiskArbitration mounts the internal disk's other volumes at boot, and a USB disk or key as soon as it is plugged in, each at `/Volumes/<name>`. CDs and DVDs are read through a USB DVD drive: data CDs through `cd9660.fs`, the HFS+ partition of an install DVD, and discs with both a UDF and an ISO 9660 volume through the ISO 9660 one, since the image has no UDF. `disktool -e` unmounts and ejects a disk or a disc. The iMac's own optical drive is found, but it did not see a DVD even under Leopard, and audio CDs are untested.

In QEMU, an ISO 9660 CD and HFS+ and FAT32 USB disks mount the same way, the FAT32 one through msdosfs and the USB disks on an EHCI controller. A disc with only a UDF volume is ejected, and one with both volumes mounts through its ISO 9660 one.

## From a controller to `/Volumes`

### SCSI everywhere

A hard disk on the iMac's SATA bus is driven by ATA commands ([Drivers](drivers.md)). Almost every other storage device speaks SCSI, a command set older than any of these buses: CD and DVD drives, USB disks and keys, FireWire disks. CD and DVD drives speak ATAPI, SCSI commands carried over the ATA bus. Each bus has a transport driver that carries SCSI commands over it: IOATAPIProtocolTransport for ATAPI, IOUSBMassStorageClass for USB, IOFireWireSerialBusProtocolTransport for FireWire's SBP-2 protocol ([FireWire](firewire.md)).

Above the transports sits one family, IOSCSIArchitectureModelFamily. It turns a device that answers SCSI commands into a disk (`IOSCSIBlockCommandsDevice`) or an optical drive (`IOSCSIMultimediaCommandsDevice`). IOStorageFamily then presents what the device holds as media and partitions, such as `disk1s2`, as it does for the SATA disk, and IOCDStorageFamily presents a CD. This is a driver stack, as [Hardware and boot basics](../background/hardware-basics.md#driver-stacks) explains.

```mermaid
flowchart TB
    subgraph USB
        U1[EHCI] --> U2[IOUSBMassStorageClass]
    end
    subgraph Optical
        A1[AppleKauaiATA] --> A2[IOATAPIProtocolTransport]
    end
    subgraph FireWire
        F1["OpenFWOHCI (no disk tested)"] -.-> F2[IOFireWireSBP2] --> F3[IOFireWireSerialBusProtocolTransport]
    end
    U2 --> S[IOSCSIArchitectureModelFamily 139.0.2]
    A2 --> S
    F3 --> S
    S --> M[IOStorageFamily: media, partitions]
    M --> D[DiskArbitration]
    D --> V["/Volumes/name"]
```

### DiskArbitration

`diskarbitrationd`, DiskArbitration's daemon, watches IOKit for disks as they appear, mounts their volumes, and tells interested programs, such as kextd, about each one. It registers with configd and notifyd when it starts ([Ethernet, DHCP and SSH](network.md)).

For each new medium, it runs the file-system bundles in `/System/Library/Filesystems`, such as `hfs.fs` or `msdos.fs`, each of which says whether it recognises the volume and gives its name; then it mounts the volume at `/Volumes/<name>`.

For an HFS+ volume, DiskArbitration learns the name and UUID by running `hfs.util`, a helper in `/System/Library/Filesystems/hfs.fs`. Without it, DiskArbitration has no UUID for the root volume, and kextd, which watches volumes to keep their caches of kexts up to date, logs at every `reboot`:

```text
error reconsidering volume /
```

On the iMac, a `reboot` of an image with `hfs.util` logged no such line.

### The console user

DiskArbitration waits for a console user before it mounts a removable or external disk, and only loginwindow, Leopard's closed graphical login, registers one. A getty or SSH login registers none, so without a setting a USB key is never mounted. Apple's servers lift that wait with `AutomountDisksWithoutUserLogin` in `/Library/Preferences/SystemConfiguration/autodiskmount.plist`, and `make-test-image` writes the same ([Making the image](../method/making-the-image.md#the-files-it-writes)).

## File systems

- HFS+: `hfs.fs`, with `hfs.util`.
- ISO 9660: `isoutil` gives DiskArbitration `cd9660.fs` for data CDs.
- Audio CDs: `cddafs` mounts them.
- FAT: `msdosfs`, with its kext, `mount_msdos`, `fsck_msdos` and `newfs_msdos`.

NFS, and the automounter that mounts it under `/net`, are in [Mail, printing, NFS and FTP](mail-printing-nfs.md).

## Partition maps

A disk's partition map says where each of its volumes lies. PowerPC Macs start from disks with an Apple partition map, Intel Macs from disks with a GUID partition table (GPT), and a third kind, a disk label, has no map and holds one volume over the whole device.

| Command | Project | Map |
|---|---|---|
| `pdisk` | pdisk 6 | Apple partition map |
| `gpt` | gpt 7 | GUID partition table |
| `disklabel` | disklabel 2 | Apple's disk label |

`pdisk -l` lists the Apple partition maps of every disk, and `pdisk` edits one. `gpt` makes a GUID partition table on a disk or a file, adds, removes and lists its partitions, by the GUID of their type. `disklabel` writes and reads a disk label and the properties in it, such as the owner and the name of the device; it works on disk devices only.

### No UDF

UDF, the file system of DVDs and Blu-ray discs, has no source in any Darwin release: none of darwinbuild's build lists, from Darwin 7 to Darwin 12, names a UDF project, and Apple's GitHub holds none. Leopard's `udf.kext` 2.0.2, its `udf.fs` bundle, `mount_udf` and `newfs_udf` are closed, so the image has no UDF: rule 2 leaves out a feature whose part is closed, unless an open replacement is written ([The rules](../method/rules.md#rule-2-the-smallest-fix-in-this-order)).

Many discs are bridge discs, with an ISO 9660 volume beside the UDF one over the same files, and `cd9660.fs` mounts that. A disc with only a UDF volume is one that no bundle recognises, and DiskArbitration-183 ejects such an optical disc when no console user is logged in (`diskarbitrationd/DAStage.c`).

## How it is built

- IOSCSIArchitectureModelFamily 139.0.2, Panther's, in place of Leopard's unpublished 200.3.6 ([D85](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d85), below). Its kexts are version 1.3.9.
- IOATAPIProtocolTransport, built against the SDK's public SCSI headers ([D36](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d36)) and one private header of Panther's family ([D37](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d37)).
- IOUSBMassStorageClass 208.0.1, with [D86](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d86).
- IOFireWireSerialBusProtocolTransport, with the FireWire family ([FireWire](firewire.md)).
- DiskArbitration 183: the framework, exporting the same 132 symbols as Apple's on `ppc`, and `diskarbitrationd`, `disktool` and `autodiskmount`.
- hfs 165.1, which builds in 8 seconds. Its `hfs.util` has the same size as in Apple's 9G55 Root, and its `ppc` code is the same as Leopard's.
- isoutil, for `cd9660.fs`; cddafs; and msdosfs, with [D92](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d92).
- pdisk 6, gpt 7 and disklabel 2, in 6 seconds or less each, with no deviation. Their programs have the same instructions and strings as Leopard 10.5.8's.

Two dependencies set the order. diskdev_cmds includes a Blu-ray header from IOBDStorageFamily, so IOBDStorageFamily's headers are built first ([D18](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d18)); and msdosfs's `newfs_msdos` links diskdev_cmds' `libdisk` (D92).

`make-test-image` copies the kexts into the image and writes `autodiskmount.plist` ([Making the image](../method/making-the-image.md)).

## What differs from Apple's

### Panther's SCSI family (D85)

Leopard's IOSCSIArchitectureModelFamily 200.3.6 was never published. Without the family, IOATAPIProtocolTransport cannot load, and no CD or USB disk appears: `extension "com.apple.iokit.IOSCSIArchitectureModelFamily" cannot be found`, then `Couldn't alloc class "IOATAPIProtocolTransport"`. The last published version is Panther's 139.0.2, and the project builds it in Leopard's place ([D85](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d85)), as it does Panther's IOATABlockStorage ([D40](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d40), [Drivers](drivers.md)). Rule 1 allows that move when Apple never published 9L30's version: build the nearest one it did publish ([The rules](../method/rules.md#rule-1-apples-release-as-published)).

The risk is that the transports were written for Leopard's family. A transport is a C++ subclass of the family's classes, and calls their virtual functions through a table of pointers, the vtable, at fixed slots. If Leopard's family had added a virtual function or changed an object's size, a transport built for it would call the wrong slot in Panther's. So the two sets of headers were compared: the SDK's copy of 200.3.6's ([D36](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d36)) and 139.0.2's own. `SCSITask.h` is the same, and the two classes that transports subclass differ only in members of `ExpansionData`, a separate structure reached through a pointer, an enum value and a property key. No virtual function and no reserved slot changes, so layouts and vtables match.

Then the other side: does each transport find in 139.0.2 every symbol it imports? [scripts/check-family-imports](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-family-imports) reads the family's source for its definitions and lists the imports that none matches ([How testing is done](../method/testing.md#linking-a-kext-without-loading-it)). Leopard's IOATAPIProtocolTransport and IOUSBMassStorageClass import nothing Panther's lacks. IOFireWireSerialBusProtocolTransport imports `IOSCSIProtocolServices::stop`, which 139.0.2 declares and never defines; it is an inherited vtable entry, which the kernel's linker fills from the superclass, as it does for 139.0.2's own vtable.

### A version number in IOUSBMassStorageClass (D86)

Panther's kexts are version 1.3.9. IOUSBMassStorageClass 208.0.1 asks for 2.0.7 of the SCSI family and is refused, so [D86](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d86) lowers that to 1.0.0, as Apple's own 2.0.1 asked. Built, it imports every symbol Leopard's 2.0.8 does but `_kOSBooleanTrue`. [Kinds of deviation](../synthesis/kinds-of-deviation.md#worked-example-a-version-number-in-an-infoplist-d86) tells why the lower number is safe.

### The smaller ones

- [D48](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d48): DiskArbitration gets build dependencies on CF, IOKitUser and Security, whose headers and frameworks it uses and which the build list does not name.
- [D92](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d92): msdosfs needs one dependency that Apple's build list omits, diskdev_cmds for `newfs_msdos`'s `libdisk`: `ld: library not found for -ldisk`. The build list gains it, a change to the build environment ([The build list's gaps](../synthesis/kinds-of-deviation.md#the-build-lists-gaps)).
- [D18](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d18): diskdev_cmds includes a Blu-ray header from IOBDStorageFamily without listing it, so its headers are built first.
- [D36](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d36): the public SCSI and ATA headers of the two unpublished Leopard families are copied from Xcode 3.1.4's SDK into the build environment.
- [D37](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d37): IOATAPIProtocolTransport includes a private SCSI header, which comes from Panther's IOSCSIArchitectureModelFamily 139.0.2; the kext imports exactly the symbols Apple's does.

## How it is proved

### In QEMU

A multi-user boot test in QEMU mounted an ISO 9660 CD at `/Volumes/D9ISO`, read-only, and HFS+ and FAT32 USB disks, the second plugged in through QEMU's monitor while the guest ran; both read back the files written on them, and `disktool -e disk3` unmounted and ejected the FAT32 one. Under our drivers, QEMU's OHCI model stopped 90 seconds after boot (`Watchdog detected dead controller`), so the disks went on its EHCI controller, as on the iMac.

In QEMU, `pdisk -l` listed the Apple partition map of the image's disk, with its `Apple_partition_map` and `Apple_HFS` partitions. `gpt create` made a GUID partition table in a file of 20 MB, `gpt add` added two HFS+ partitions to it, of 8,192 blocks and of the rest, and `gpt show` listed them between the two copies of the table.

Another boot test in QEMU inserted two discs made with `hdiutil makehybrid` through QEMU's monitor. The one with only a UDF volume (`-udf`) was ejected within 10 seconds of going in. The bridge disc (`-udf -iso`) was mounted through `cd9660.fs`, and its two files read back with the MD5 they were written with.

### On the iMac

A boot test on the iMac, with an `/etc/fstab` added for that test only to keep them read-only, mounted `Tiger` and `Leopard` at boot, and a USB key as soon as it was plugged in, with `nodev, nosuid, noowners` as Leopard does, reading 128 MB from it in 13.7 seconds. The optical drive was found. The same boot test checked `bless`, which [Booting](booting.md) explains: `bless --mount / --setOF` set `boot-device` to `sata/k2-sata@0/@0:4,\\:tbxi`, and `reboot` started Darwin 9 without the Startup Manager; `bless --mount /Volumes/Leopard --setOF` and `reboot` went back.

The iMac's own optical drive did not see a DVD even under Leopard, and ejected it after half a minute, so another boot test on the iMac read CDs and DVDs through a USB DVD writer, each one read under Leopard as well for reference. Darwin 9 mounted each one read-only, the DVD-RW at boot and the others as they went in: a CD-R through `cd9660.fs`, the HFS+ partition of a Mac OS X 10.4 install DVD, and a DVD-RW with UDF and ISO 9660 volumes through `cd9660.fs`, where Leopard had used its UDF. The CD-R's 40 files, five files of 583 MB from the install DVD, and 39 of the DVD-RW's 40 files read back with Leopard's MD5, and so did the raw sectors: the CD-R's whole track, the first 256 MB of the install DVD and the first 181 MB of the DVD-RW. The 40th file is `syslinux/boot.cat`, the disc's El Torito boot catalog, to which its UDF side gives no data and its ISO 9660 side the 2,048 bytes of the catalog's sector. `disktool -e` ejected each disc.

## What is missing

- The iMac's own optical drive, which did not see a DVD even under Leopard.
- Audio CDs: none was at hand, so `cddafs` is untested.
- UDF: Leopard's is closed and no release published one, so a disc with only a UDF volume is ejected; a bridge disc mounts through its ISO 9660 volume. An open UDF could be ported from FreeBSD ([What does not work yet](../synthesis/not-yet.md)).
- FireWire disks, which no test has used ([FireWire](firewire.md)).
- In QEMU, a CD on the root disk's bus lost the root disk; this was not investigated.

## Where to look

- DEVIATIONS.md: [D85](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d85) and [D86](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d86) for the SCSI family, [D36](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d36) and [D37](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d37) for its headers, [D92](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d92) for msdosfs, [D18](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d18) for diskdev_cmds.
- [patches/IOUSBMassStorageClass-208.0.1/](https://github.com/nyg/PowerDarwin/blob/master/patches/IOUSBMassStorageClass-208.0.1/).
- Scripts: [make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image) (`autodiskmount.plist`, the kexts kept and removed), [boot-qemu](https://github.com/nyg/PowerDarwin/blob/master/scripts/boot-qemu) (the USB disk), [check-family-imports](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-family-imports).
- In DiskArbitration-183: `diskarbitrationd/DAStage.c`, which ejects an optical disc that no bundle recognises. In kext_tools-117.4: `watchvol.c`.
- [Drivers](drivers.md), for the SATA disk and Panther's IOATABlockStorage; [FireWire](firewire.md), for SBP-2; [Booting](booting.md), for `bless`.
