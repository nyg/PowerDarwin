# Start here

PowerDarwin builds Darwin 9.8, the open core of Mac OS X 10.5.8 Leopard (build `9L30`), for PowerPC Macs, from the sources Apple published, and boots it. Every file on its disk image is built from source by the project or written by its scripts; nothing is copied from Apple's own installation of Leopard.

This book explains how, for a reader who knows Unix but has never worked on Darwin, Mac OS X's internals, PowerPC Macs, firmware or drivers. It explains each of those where it first matters, and again in the [glossary](reference/glossary.md).

## What it does

Two machines run the image: QEMU's `mac99`, an emulated G4 Power Mac that anyone can run, and an iMac G5 (`PowerMac12,1`), a real Mac used as the reference. On them, PowerDarwin:

- boots to a login prompt, or to a single-user shell, from its partition, and on the iMac from a USB key that holds the image, without its internal disk ([Booting](system/booting.md));
- boots with nothing in its log but what Apple's own files or the missing closed parts cause ([launchd, startup and the system log](system/startup.md));
- keeps the time, restarts and switches off, through OpenSMU on the iMac and an open driver for its PMU in QEMU ([The clock, restart and power-off](system/clock-and-power.md));
- takes logins on the console and over SSH, and runs securityd ([Logins, accounts and passwords](system/accounts.md), [Security and login sessions](system/security.md), [Ethernet, DHCP and SSH](system/network.md));
- brings up Ethernet, and on the iMac joins a WPA2 Wi-Fi network at boot, through an open driver and an open firmware for its AirPort Extreme ([OpenBCM43](synthesis/openbcm43.md));
- mounts its disks, USB keys and CDs as they appear, on the iMac CDs and DVDs through a USB drive ([Disks, CDs and file systems](system/disks.md));
- on the iMac, makes a partition the startup disk with bless ([Booting](system/booting.md#bless-and-the-startup-disk));
- on the iMac, plays sound, drives the fans as quietly as Leopard does, and keeps the GPU and the north bridge cooler at idle than Leopard does, through an open kext that gates the GPU's clocks and lets its PCI Express link idle ([Sound](system/sound.md), [Heat](system/heat.md));
- on the iMac, brings the FireWire bus up through an open driver, with no FireWire device tested ([FireWire](system/firewire.md));
- runs everyday commands ([Everyday commands](system/commands.md));
- on the iMac, compiles and links C and C++ programs with the release's own compilers, built from source, runs Perl, Python and Ruby, and shares a folder with another Mac through Samba ([Compilers, Perl, Python and Ruby](system/compilers-and-languages.md), [Samba](system/samba.md)).

[What does not work yet](synthesis/not-yet.md) lists the rest.

## What makes it different

Apple's last bootable Darwin was [8.0.1](https://opensource.apple.com/static/iso/release-notes-8.0.1.txt), in 2005; after that, Apple published sources only. The earlier Darwin 9 builds we know of either target Intel machines or stop before a bootable system ([the history](background/history.md)). This project:

- builds the image from Apple's published sources, at the exact versions of Mac OS X 10.5.8, or, where Apple published none at that version, from another Apple release's source or from code written for PowerDarwin;
- changes those sources as little as possible, and lists every change with its reason;
- writes open drivers where Apple's are closed and the system cannot do without them, such as [OpenSMU](synthesis/opensmu.md) for the iMac G5's system management unit;
- keeps the scripts that repeat the build.

## How the book is organised

- **Background**: what Darwin is, its history, the hardware and boot ideas the rest of the book uses, PowerPC Macs and QEMU, and the boot chain from power-on to `login:`.
- **Method**: where the sources come from, how darwinbuild builds them, the project's rules, how the disk image is made, and how it is tested.
- **The system**: one chapter per part of the system, each with what works, how it works and is built, what differs from Apple's and why, how it is proved, and what is missing. The project's own drivers for the power controllers and Wi-Fi, OpenSMU, OpenPMU and OpenBCM43, have chapters of their own.
- **Limits**: what stays closed and why, what does not work yet, and two studies, of Wi-Fi's chips and of Bluetooth.
- **Reference**: the kinds of change the project had to make, the glossary, every binary compared with Leopard's, and indexes of deviations and projects.

## Three ways to read it

- To understand the system: Background, then The system in order.
- To rebuild the image: Method, then the chapters of The system for the projects each one builds.
- To build another Darwin, or for another Mac: Kinds of deviation and What stays closed, then the chapters they point to.

## Conventions

- "Our" before a name means built by this project from Apple's source: "our kernel" is xnu built here, "Apple's kernel" the one Leopard ships. "Ours" as a label, in tables and diagrams, means code the project wrote itself, such as OpenSMU.
- A deviation is any change from Apple's sources or build. Each has an ID, such as [D81](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d81), and a row in [DEVIATIONS.md](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md).
- Commands, files and log lines are in `code`, and log lines are quoted exactly.
- Each chapter starts with what you will learn and ends with where to look in the repo.

PowerDarwin is an independent project, not affiliated with, endorsed or sponsored by Apple Inc. Apple, Mac, Mac OS, iMac and Power Mac are trademarks of Apple Inc., and PowerPC is a trademark of IBM; the other names belong to their owners.
