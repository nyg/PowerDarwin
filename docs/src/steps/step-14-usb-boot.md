# Step 14: booting from a USB key

## What you will learn

- Why a boot from a USB key reads the key twice: first through the firmware's own drivers, then through the kernel's.
- How the iMac G5's Open Firmware names a USB key, and why its Startup Manager does not list one.
- How the kernel finds its root volume on the key by the volume's UUID, and which drivers the driver cache needs for it.
- What QEMU can test of it, and why its USB controller needed an interrupt of its own.

## The goal

README.md sets it as: "A USB key holding the image boots the iMac G5 to the same system, with no internal disk involved."

Until this step, an iMac G5 (`PowerMac12,1`) started the image only from a partition of its internal disk, restored there with `asr` from Leopard on another partition ([How testing is done](../method/testing.md)). A key carries the whole system on its own: BootX, the kernel, the driver cache and the root volume.

The release image needs no change for it. Written whole onto a key, byte for byte, it starts the iMac from Open Firmware's prompt, and the kernel mounts its root volume from the key.

## Background: two readers of one key

A boot from any disk has two halves ([the boot chain](../background/boot-chain.md)). In the first, Open Firmware reads the disk with its own drivers: it finds the partition, reads the volume's blessed folder and starts BootX, which reads the kernel and the driver cache through the same firmware. In the second, the kernel runs its own drivers, finds the root volume and mounts it; the firmware is no longer used.

For the internal disk, both halves were proved in Step 1: Open Firmware's SATA driver in the first, our AppleK2SATA and IOATABlockStorage in the second ([Step 1, part 2](step-1-drivers-and-bootx.md)). For a USB key, both change. Open Firmware reaches the key through its own USB driver, and the kernel through the USB stack of [Step 9](step-9-disks-and-devices.md):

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

## The firmware's half

The iMac's boot ROM is version 5.2.6f1. Its USB ports hang off one NEC chip with three PCI functions on the bridge `pci@2`: two OHCI controllers for USB 1.1, `usb@b` and `usb@b,1`, and an EHCI controller for USB 2.0, `usb@b,2`. Open Firmware drives the OHCI ones. At power-on it looks for USB mass-storage devices and gives the first one it finds a device alias, `ud`; with a key in one of the iMac's ports, `devalias ud` prints `/ht@0,f2000000/pci@2/usb@b/disk@2`.

The image has an Apple Partition Map, whose first partition is the map itself and whose second is the HFS+ volume ([Making the image](../method/making-the-image.md)). So the key boots with the device path `ud:2,\\:tbxi`, the file of type `tbxi` in the blessed folder of partition 2 of the USB disk, the same form as the internal disk's path. At Open Firmware's prompt, which Command-Option-O-F held at power-on opens:

```
0 > boot ud:2,\\:tbxi
```

BootX then reads the kernel and the driver cache through the firmware, at USB 1.1's speed, and writes into the device tree's `/chosen` node the path it came from, as `bootpath`, and the volume's UUID, as `boot-uuid`.

The Startup Manager, which Option held at power-on opens, does not list the key: it showed the iMac's internal volumes only. Owners of other USB 2.0 PowerPC Macs, G5s among them, report the same menu without their keys; only the prompt reaches one. bless cannot make the key the startup disk either: bless 63.2's `--setOF` builds the device path from the kernel's device-tree plane, and the kernel places no USB disk there, as `ioreg -p IODeviceTree` shows on Leopard.

## The kernel's half

### Finding the root volume

BootX 81 takes the root volume's UUID from `Root UUID` in `com.apple.Boot.plist`, and with none there, which is the image's case, from the volume it booted from; it writes it into `/chosen` as `boot-uuid`. xnu 1228.15.4's `IOFindBSDRoot` prefers `boot-uuid` to any other way of naming the root, logs `rooting via boot-uuid from /chosen`, and waits for a resource named `boot-uuid-media`. AppleFileSystemDriver 12 publishes that resource for the first disk whose HFS+ volume has that UUID. The kernel names the disk it found, logs `Got boot device` with its path, then `BSD root` with its BSD name, and mounts it. A volume's UUID is computed from two words of its volume header, which a byte-for-byte copy keeps and `asr` replaces: a key written from the image and a partition that `install-image` restored from it have different UUIDs, while two keys written from it have the same, and with both plugged in, either could become the root.

### The driver cache

`make-test-image` builds the driver cache with `kextcache -l`, which takes every kext whose `OSBundleRequired` is `Root` or `Local-Root`. Every kext on the way from the PCI bus to the key's volume is one of the two:

| `OSBundleRequired` | Kexts |
|---|---|
| `Root` | IOPCIFamily, AppleMacRiscPCI, IOUSBFamily with AppleUSBEHCI, AppleUSBOHCI, AppleUSBHub and IOUSBCompositeDriver |
| `Local-Root` | IOUSBMassStorageClass, IOSCSIArchitectureModelFamily with IOSCSIBlockCommandsDevice, IOStorageFamily, AppleFileSystemDriver |

So the driver cache that boots the internal disk also holds the drivers for the key, and the kernel finds it without waiting. A missing driver would show as `Still waiting for root device`, logged every 60 seconds, as in Step 1.

## In QEMU

OpenBIOS, the firmware of QEMU's `mac99`, cannot read a USB disk: it logs `annot manage 'EHCI USB controller' PCI device type 'usb'` and skips the controller. So QEMU cannot test the firmware's half, and tests the kernel's half with BootX loaded from an IDE disk. That disk is a copy of the release image whose volume UUID was changed, so that it cannot be taken for the root, and whose `com.apple.Boot.plist` names the USB disk's volume as `Root UUID`. The USB disk is the release image as published, on the EHCI controller that [scripts/boot-qemu](https://github.com/nyg/PowerDarwin/blob/master/scripts/boot-qemu) adds when given a fourth argument:

```sh
scripts/boot-qemu ide.img "-v -s" "" usb.img
```

In single-user mode, the kernel logged `rooting via boot-uuid from /chosen` with the USB volume's UUID, `Got boot device` with a path through AppleUSBEHCI, IOUSBMassStorageClass and `QEMU USB HARDDRIVE`, then `BSD root: disk1s2`, and the shell came up about 25 seconds after QEMU started.

A multi-user boot stopped about 30 seconds after the kernel started, with AppleUSBEHCI's `Found a transaction past the completion deadline on bus 0x10, timing out!`. QEMU's trace showed that the transfer had completed on its side, and that the guest never saw it end. In `mac99`, a PCI device's interrupt depends on its slot and pin, and the EHCI controller, which QEMU put in the slot after the sungem Ethernet card's, shared its interrupt with that card; the same boot with no network card reached the first-boot prompt. `boot-qemu` now puts the controller in slot `0x11`, with an interrupt of its own. With it, the multi-user boot from the USB disk reached the first-boot prompt with the network card in, SSH answered 2 minutes after QEMU started, `mount` showed `/` on `disk1s2`, and `system.log` held the same lines as a boot of the same image from the IDE disk, but for the boot device. On the iMac, the three USB controllers share one interrupt and the Ethernet chip has its own, so this sharing has no counterpart there.

## How it was proved

The release `9L30-1`'s image, unpacked, was written to a 16 GB USB 2.0 key with `dd` on a current Mac, in place of the GUID partition map that the key had held. On the iMac, the USB DVD drive that earlier tests used was unplugged, so that the key was the only USB disk, and the key went into one of the iMac's own USB ports.

Held at power-on, Option showed the Startup Manager with the internal disk's three volumes and not the key. Command-Option-O-F opened Open Firmware's prompt, where `devalias ud` printed `/ht@0,f2000000/pci@2/usb@b/disk@2` and `boot ud:2,\\:tbxi` started the image. Its first boot asked for root's password on the console, made the SSH host keys and turned SSH on, and root logged in at the console's `login:` prompt.

Over SSH, everything on the way came from the key:

| Check | Result |
|---|---|
| `/chosen` `bootpath` | `/ht@0,f2000000/pci@2/usb@b/disk@2:2,\\:tbxi`, the key, through the firmware's OHCI controller |
| `/chosen` `boot-uuid` | `EDF7C6A8-DAED-3F5D-9FA7-EB51CBC13EAE`, the release image's volume |
| kernel log | `rooting via boot-uuid from /chosen`, then `Got boot device = …/usb@B,2/AppleUSBEHCI/Mass Storage@4b300000/…/Generic Flash Disk Media/IOApplePartitionScheme/disk image@2` and `BSD root: disk1s2` |
| `mount` | `/dev/disk1s2 on / (hfs, local, journaled)` |

The internal disk's three volumes, `disk0s3` to `disk0s5`, were mounted under `/Volumes` after the boot, as DiskArbitration mounts every disk it finds ([Step 9](step-9-disks-and-devices.md)); none of them took part in the boot. The kernel drives the key through the EHCI controller at USB 2.0's high speed, where the firmware used OHCI: `dd` read 64 MB from the key at 14.1 MB/s.

The rest was the system that the internal disk starts. `en0` came up at 1000baseT, full duplex, and took its address by DHCP; SSH logins worked; ntpd set the clock from its server; 66 kexts were loaded. `system.log` held 54 lines, which differ from a boot of the same image from the internal disk in two: DirectoryService started twice, since the first boot restarts it after writing root's password, and OpenFWOHCI logged `PHY register 5 read timed out` in place of its line naming the FireWire PHY, though the FireWire controller and its local node still attached. `reboot` restarted the iMac into Leopard, its startup disk, which the boot from the key had not changed.

## What is still missing

- The Startup Manager does not list the key, so it starts only from Open Firmware's prompt. Whether `setenv boot-device ud:2,\\:tbxi` makes it the startup disk is not tried.
- Only the iMac G5 has started from a key. Other PowerPC Macs' firmware may name USB disks differently, or not read them at all.
- The key was written with `dd` on macOS; the `dd` command for Linux in README.md, and `install-image --disk=` onto a key, are not tried.
- OpenFWOHCI's timeout on PHY register 5 was seen once, at this boot, and not followed up.

## Where to look

- README.md: Step 14, and "Install it", for writing the key and starting from it.
- [scripts/boot-qemu](https://github.com/nyg/PowerDarwin/blob/master/scripts/boot-qemu): the EHCI controller in slot `0x11`.
- In BootX 81: `bootx.tproj/sl.subproj/main.c`, which sets `boot-uuid`.
- In xnu 1228.15.4: `iokit/bsddev/IOKitBSDInit.cpp`, `IOFindBSDRoot` and `boot-uuid-media`.
- In AppleFileSystemDriver 12: `AppleFileSystemDriver.cpp`, which computes a volume's UUID and publishes `boot-uuid-media`.
- In kext_tools 117.4: `kextcache.8`, for `-l`. In IOUSBMassStorageClass 208.0.1: `OSBundleRequired` in its project file.
- In bless 63.2: `libbless/OpenFirmware/BLGetOpenFirmwareBootDevice.c`, which builds the device path that `--setOF` writes.
