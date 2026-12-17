# How testing is done

## What you will learn

- The three test benches, a chroot on the build machine, QEMU's `mac99` and a real Mac, and what each can and cannot prove.
- How `scripts/boot-qemu` starts the image, and how a test talks to it: the serial log, SSH through a forwarded port, and typing and screenshots through QEMU's monitor.
- How one test cycle goes on the test Mac, an iMac G5 (`PowerMac12,1`), from the build to Leopard again.
- How our binaries are compared with Leopard's: imports and exports, section sizes, the code of every binary of a release, disassembly, and `kextload -n`.
- On which machine each part of the system is proved.

## Three benches

A build that succeeds proves only that the compiler and the linker were satisfied. Whether the result runs is tested on three benches, each closer to a real Mac and slower to use than the one before.

### A chroot on the build machine

`chroot` runs a program with another folder as its `/`, so that every path it opens is looked up in that folder. A folder holding only our Roots is then a small Darwin 9 system without a kernel of its own: its programs run on the build machine's kernel, but load only our libraries.

The first test of our files was such a folder: the Roots of Libsystem, Libm, dyld, bash, ncurses (without Apple's prebuilt `libncurses.5.dylib`), libiconv, libgcc, bsm, libutil, libedit, launchd, file_cmds, shell_cmds and diskdev_cmds, 3,383 files. Our `/bin/sh` ran on our dyld and our libSystem, and `ls`, `mount` and `fsck_hfs` ran. `launchctl` stopped at `dyld: Library not loaded: /System/Library/Frameworks/IOKit.framework/Versions/A/IOKit`, which showed the next projects to build. With the Roots of IOKitUser, CF, ICU, objc4, autozone, libstdcxx and zlib added, `launchctl help` ran, and dyld loaded only our files. `make-test-image` copies the same Roots first ([Making the image](making-the-image.md)).

A chroot has a limit that matters on Darwin. Programs find launchd, and through it every other daemon, by Mach messages, not by paths, and a chroot does not change which launchd a program reaches: it is the build machine's own, running Leopard. A command that talks to launchd from inside the chroot would therefore ask Leopard's launchd to start or stop Leopard's jobs. Only commands that do not talk to launchd were run there. Our `launchd` itself refused, as it does whenever it is not process 1: `This program is not meant to be run directly.`

A chroot of the image itself, on the build machine, lets the compiler, Perl, Python, Ruby and Samba's `smbd` run on the image's own files, and the current Mac mounted the share that smbd served from there ([Compilers, Perl, Python and Ruby](../system/compilers-and-languages.md), [Samba](../system/samba.md)). It found two gaps in the image before any boot, `libSystemStubs.a` and CarbonCore's `MacTypes.h`.

The BuildRoot is a chroot too, and every build tests the Roots installed in it. Our `/bin/sh` showed its parser bug there, as ncurses failing to build ([D20](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d20)).

### QEMU's `mac99`

QEMU emulates a whole PowerPC Mac on the current Mac. Its `mac99` machine is a G4 Power Mac, `PowerMac3,1`, with OpenBIOS as its Open Firmware ([PowerPC Macs](../background/powerpc-macs.md)). It is the bench anyone can run: no PowerPC Mac is needed, and nothing has to be restored before a test.

[scripts/boot-qemu](https://github.com/nyg/PowerDarwin/blob/master/scripts/boot-qemu) `<raw image> [boot-args] [CD image] [USB disk image]` starts it:

```sh
exec qemu-system-ppc \
   -M mac99,via=pmu \
   -m 1024 \
   -drive file="$image",format=raw,media=disk \
   ${cd_args[@]+"${cd_args[@]}"} \
   ${usb_args[@]+"${usb_args[@]}"} \
   -boot c \
   -prom-env "boot-args=$boot_args" \
   -g 1024x768x32 \
   ${display_args[@]+"${display_args[@]}"} \
   -nic user,model=sungem,hostfwd=tcp:127.0.0.1:"$ssh_port"-:22 \
   -monitor unix:"$monitor",server,nowait \
   -serial file:"$serial_log.serial.log"
```

- `via=pmu` gives the machine a PMU, the power controller of many G4 Macs, and puts its keyboard on USB.
- `-prom-env` sets the Open Firmware variable `boot-args`, the kernel's arguments, before the machine starts: `-v -s` by default, a verbose boot to a single-user shell, or `-v` for a multi-user boot.
- On macOS, `-display cocoa,zoom-to-fit=on` scales the 1024×768 screen to the window, so the window can be made larger than the screen's pixels. On Linux, QEMU opens its own default window, GTK's or SDL's.
- The optional CD image goes where QEMU's own CD drive would, on the second IDE bus, and the optional USB disk on an EHCI controller that the script adds, `-device usb-ehci`, since QEMU's OHCI model stops (below). The controller sits in PCI slot `0x11`, where its interrupt is its own: in the default slot it shares one with the sungem Ethernet card, and a multi-user boot from the USB disk then stops with its transfers timing out.
- `-nic user,model=sungem` gives the guest a model of Apple's GMAC Ethernet, the chip of the iMac, on QEMU's user network: QEMU answers DHCP with `10.0.2.15` and is the name server at `10.0.2.3`. `hostfwd` forwards port 2222 of the current Mac, or `QEMU_SSH_PORT`, to the guest's port 22, so SSH reaches the guest at `127.0.0.1`.
- `-monitor` opens QEMU's monitor, its command line, on a Unix socket named by `QEMU_MONITOR`, `/tmp/darwin9-qemu.sock` by default. Through it, a script can press keys in the guest, take a screenshot of its screen, or plug in a disk while the guest runs, as the FAT32 disk test does ([Disks, CDs and file systems](../system/disks.md)).
- `-serial` writes the guest's serial port to a log file beside the image.

Where there is no SSH, as in a single-user boot, tests are typed at the guest's console. [scripts/qemu-type](https://github.com/nyg/PowerDarwin/blob/master/scripts/qemu-type) `<monitor socket> <screenshot.png> <line>...` does it: it turns each character of each line into the monitor's `sendkey` command, `sendkey shift-4` for `$`, presses Return, waits four seconds, and at the end saves the screen with `screendump`, converted to PNG. The screenshots in [reference/qemu-userland-test/](https://github.com/nyg/PowerDarwin/blob/master/reference/qemu-userland-test/) are such screen dumps, some cropped. Its `kextstat.txt`, the drivers our kernel loaded from a driver cache of Leopard's kexts, was written to the image by the guest and read back on the current Mac.

What QEMU cannot prove is anything about the iMac. `mac99` is a G4 with a PMU, a UniNorth north bridge and ATA disks; the iMac has a G5, a U4, an SMU and SATA disks, and its drivers have nothing to match in QEMU. Its PMU has OpenPMU in place of the closed ApplePMU, for the clock, restart and power-off, but not for sleep or the PMU's interrupts ([OpenPMU](../system/openpmu.md)). And its models are not real hardware: its model of the OHCI USB controller stops about 90 seconds after boot under our drivers, where its EHCI controller works ([Disks, CDs and file systems](../system/disks.md)).

### A real Mac: the iMac G5

A real Mac is the only bench that tests the drivers of real hardware, its firmware, and the timing of a real boot. The project's test Mac is the iMac, the reference machine on which every part of the system is proved, but for OpenPMU, which runs in QEMU alone.

The image goes onto a spare partition of the iMac's disk, at least as large as the image, named `Darwin9`, beside Leopard's own. Leopard, started on the iMac, copies the image onto that partition with `asr`, Apple Software Restore, as `install-image` does on any PowerPC Mac ([Making the image](making-the-image.md)).

Three ways start the iMac from `Darwin9`:

- From Open Firmware's prompt, which Command-Option-O-F held at power-on opens. There, a test sets the kernel's arguments and boots the partition by its device path: `setenv boot-args -v -s`, then `boot sata/k2-sata@0/@0:4,\\:tbxi`, which asks for the file of type `tbxi` in the blessed folder of the SATA disk's partition 4 ([the boot chain](../background/boot-chain.md)), where 4 is that partition's number on the SATA disk, as `diskutil list` shows it on Leopard.
- From the Startup Manager, which Option held at power-on opens and which lists every volume with a blessed folder. Tests choose `Darwin9` there; `boot-args` keeps the `-v` set at the prompt.
- With `bless`. Our own `bless --mount / --setOF` makes the running system the startup disk, by setting Open Firmware's `boot-device`, and Leopard's `bless --mount /Volumes/Darwin9 --setOF` does the same from Leopard.

To start from a USB key, the image goes onto the key, written whole with `dd` on the current Mac, and the iMac starts from it at Open Firmware's prompt with `boot ud:2,\\:tbxi`, `ud` being the firmware's alias for the first USB disk it finds; the Startup Manager does not list a key ([Booting](../system/booting.md)).

Leopard is the iMac's default startup disk, so `reboot` from Darwin 9 returns to Leopard; after a test that used `bless`, `bless --mount /Volumes/Leopard --setOF` sets it back.

Every multi-user test logs in over SSH from the current Mac, without anyone at the iMac. [scripts/ssh-root](https://github.com/nyg/PowerDarwin/blob/master/scripts/ssh-root) `<host> <port> <command>` does it in one command, for the iMac on port 22 as for QEMU's forwarded port. It reads the test password from `DARWIN9_ROOT_PASSWORD`, types it once, when sshd asks, and returns the command's exit status; asked for a password a second time, it stops with an error and types nothing. It also turns on the older key-exchange and host-key algorithms that OpenSSH 5.1 offers and a current client turns off, and does not keep the host key, since every new image gets new ones, from `configure-image`. A test image gives root the test password, and takes it over SSH once `configure-image --password-login`, or `install-image` with passwords allowed, has turned SSH on ([Making the image](making-the-image.md#setting-it-up)).

X11 is tested without a screen. [scripts/check-x11](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-x11) `<host> <port> <screenshot.png> [<shell line>...]` logs in with `ssh-root`, starts Xvfb, the X server whose screen is only memory, on display `:1`, runs each line there, lists the windows with `xwininfo`, saves the screen with `xwd`, and writes it on the current Mac as a PNG. It fails if Xvfb does not start, if the screen is all one colour, or if no window bears a name given with `--expect`.

XDarwin, the X server of the machine's own screen, is tested on QEMU's screen, keyboard and mouse instead, which `check-x11` does not use. [scripts/check-xdarwin](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-xdarwin) `<host> <port> <monitor socket> <folder>` logs in with `ssh-root` and starts `/usr/X11/bin/X :0` and the clients; QEMU's monitor presses keys with `sendkey`, moves the mouse with `mouse_move` and clicks with `mouse_button`; `xev`, run under `script -t 0` so that each event reaches its log at once, shows what the server delivered; and `screendump` saves what the framebuffer shows, which the script writes into the folder as PNG files. It stops at once, and names the process, if a running server already holds display `:0`, such as the one that xdm's launchd job starts at boot ([X11](../system/x11.md#xdm-at-boot)). It fails if X does not answer, if a screen is all one colour, if a pressed key is missing from `xev`'s log or is synthetic, if no motion or button event arrives, if two screens three seconds apart are the same, if a server is left after `TERM` or `KILL`, or if a restart fails. With `--no-keyboard`, the monitor's `device_del` takes QEMU's keyboard out before the server starts, and `device_add usb-kbd` puts one back while it runs ([X11](../system/x11.md#xdarwin-in-qemu)). A login through xdm, started by hand or by its launchd job at boot, is tested by hand, with `qemu-type`, since it types a password.

On the iMac, XDarwin is tested by hand, with a USB keyboard and a USB mouse: the same commands run over SSH with `ssh-root`, and a person at the iMac types on the keyboard, moves and clicks the mouse, and says what the screen shows, while `xev`'s log, read over SSH, shows what the server delivered ([X11](../system/x11.md#xdarwin-on-the-imac)).

What is measured depends on the part tested. The time from boot to the first SSH login, 18 seconds on the iMac with BootCache's playlist ([Booting](../system/booting.md)), shows how cleanly the system boots. `/var/log/system.log`, read over SSH, shows every error of a boot. `ioreg` prints the IORegistry, and with it the drivers that matched, OpenSMU's sensor readings and fan speeds, and the sound driver's controls. Some things can only be seen at the machine: whether `shutdown -h now` switched the iMac off, which a test also checks by watching it stop answering `ping`, 33 seconds after the command ([The clock, restart and power-off](../system/clock-and-power.md)); and whether the fans are quiet, or the speakers play a tone.

Leopard, started on the same iMac, is measured the same way, so that Darwin 9 is compared with it under the same conditions: the fan speeds and temperatures were read on both the same day ([Heat](../system/heat.md)), and the clock that Darwin 9 wrote was read back by Leopard ([The clock, restart and power-off](../system/clock-and-power.md)). [Leopard's captures on the iMac](https://github.com/nyg/PowerDarwin/blob/master/reference/imacg5/) keep what Leopard runs on the iMac, captured once: the drivers it loads (`kextstat.txt`, `loaded-kexts.tsv`), the kexts it has, its packages, and the first lines of its kernel's boot log. Its full IORegistry and NVRAM are kept out of the repo, as they identify the machine.

### One test cycle on the iMac

```mermaid
sequenceDiagram
    participant M as current Mac
    participant B as build machine
    participant L as Leopard, on the iMac
    participant D as Darwin 9, on Darwin9
    M->>B: stage-sources, stage-roots, prepare-buildroot
    B->>B: darwinbuild the projects
    B->>B: make-test-image, check-image
    B->>L: the image
    L->>L: asr restores the image onto Darwin9
    L->>D: restart, through the Startup Manager or bless
    D->>D: boots
    M->>D: ssh-root: commands, ioreg, system.log
    M->>D: ping, and a look at the machine
    D->>L: reboot to the default startup disk
    M->>M: note the result, in a log not published
```

## Comparing with Leopard's binaries

A system that boots can still differ from Apple's in ways no test shows at once: a function missing from a library, a driver compiled from source that is not the one Apple shipped. So each project's build is also compared with Leopard's binary of the same version, at the same path, on the build machine's own Leopard 10.5.8. Of the 1,222 binaries on the image of release `9L30-2` that Leopard also has, 1,124 import and export the same symbols as Leopard's, 70 export the same symbols and import others, and 28 export other symbols, among them the stand-ins for closed or unpublished parts ([DEVIATIONS.md](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md)); the code of 1,027 is the same as Apple's, byte for byte. [Binaries compared with Leopard's](../reference/binaries.md) lists every one.

### Symbols and sections

A Mach-O binary lists the symbols it exports, the functions and data it offers to others, and the symbols it imports, which the dynamic linker or the kernel's kext loader must find elsewhere. `nm -u` prints the imports, `nm -g` the exports, `size` the sizes of its code and data segments, and `lipo -info` its architectures. [scripts/cmp-binaries](https://github.com/nyg/PowerDarwin/blob/master/scripts/cmp-binaries) `<build folder> <Leopard root> <project>...` runs on the build machine, which holds both our Roots and Leopard; a Leopard root of `/` names the running system. It runs all four on every Mach-O file of a project's latest Root and on Leopard's file at the same path, `lipo -info` on the whole file and the others on the PowerPC slice, and prints one line per file, with the first lines of any difference.

Two builds of one source with the same compilers import and export the same symbols, and their sections have the same sizes, unless something in the build differs. When ours match, the build is Apple's: IONetworkingFamily exports the same 833 symbols as Apple's kext and imports the same 548, Security.framework exports the same 734 functions. When they differ, the difference is explained, and it usually points at something the published source lacks: our IONDRVSupport has no `IOATINDRV` and `IOATI128NDRV` classes, which are not in the source, and its `__TEXT` segment is 82,480 bytes against Apple's 91,560.

### Every binary of a release

[scripts/cmp-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/cmp-image) `<image.dmg> <Leopard root> [<build folder>]` runs on the build machine too, as root. It mounts an image read-only and makes the same comparison for every Mach-O file and static archive on it, against Leopard's file at the same path, and adds the code itself. For each file it prints one line of a table: the project whose Root in the build folder holds the path, both files' architectures, whether the two files are the same byte for byte, the numbers of imports and exports and whether the lists are the same, the size of the `__text` section, which holds the code, and how much of that code the two files share.

Two builds of one source by the same compiler give the same code, byte for byte, and the table says so when they do. When they do not, `cmp-image` counts what they share. A PowerPC instruction is one 32-bit word, and many words hold part of an address: how far away the target of a jump or a call is, or the offset of a variable or a string from a register that points near it. Such a word changes when anything in between grows by one instruction, though the instruction does the same. So `cmp-image` sets those fields to zero: the target of an unconditional jump or of a call, and the 16-bit constant of an instruction that loads or stores at an offset from a register, adds a constant to a register, or sets a register's upper half. It leaves the offsets from the stack pointer, which are a function's own, and the constants loaded into a register by themselves. It then takes every run of four consecutive instructions of each section, and counts the runs that both sections hold, wherever they sit, so that a function the linker placed elsewhere still counts. The share is that count over the number of runs of the larger section. One instruction that differs changes the four runs it is part of, so the share falls faster than the number of instructions that differ.

The table of the image of release `9L30-2` is [docs/binaries-9L30-2.tsv](https://github.com/nyg/PowerDarwin/blob/master/docs/binaries-9L30-2.tsv), and [Binaries compared with Leopard's](../reference/binaries.md) shows it, made by [scripts/make-book-binaries](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-book-binaries) each time the book is built. The last field of each line names the packages that installed the build machine's file, from the lists of files that Leopard's Installer keeps in `/Library/Receipts/boms`. They tell Leopard's own files from those of Xcode 3.1.4: Leopard itself has no compiler, and Xcode's compilers, assembler and linker are later versions than those of Leopard's build list, which the image holds. The page keeps those 109 files apart.

### Disassembly

For a few binaries, the comparison goes down to the instructions. `otool -tV` disassembles a binary function by function. [scripts/cmp-disassembly](https://github.com/nyg/PowerDarwin/blob/master/scripts/cmp-disassembly) compares Apple's binary and ours:

```text
cmp-disassembly <apple.dis> <ours.dis> <apple.cstring> <ours.cstring> <apple.nm> <ours.nm> [function...]
```

It is a Python 3 program, which Leopard's Python 2.5 cannot run, so it runs on the current Mac. Its six inputs are text files made on the build machine, three for each binary:

- `otool -arch ppc -tV <binary>`, the disassembly of the PowerPC slice;
- `otool -arch ppc -v -s __TEXT __cstring <binary>`, the `__cstring` section, which holds the binary's C strings;
- `nm -arch ppc <binary>`, its symbol table.

It compares the two disassemblies function by function. Addresses differ between any two builds, so it compares a branch's target as an offset from the start of its function, and the address of a string as the string itself. It prints how many functions are identical and which differ, and a diff of any function named.

That is how AppleMacRISC4PE, the iMac's platform driver, was checked: 116 of its 123 functions are the same instruction for instruction, 2 differ only in a line number that a `panic` message quotes, and the last 5 are shorter, because the published source leaves parts of them out ([D39](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d39)). BootX was compared word by word: of the 43,061 words of its XCOFF file, 600 differ, 583 of them stack-frame offsets in loads, stores and additions.

### Linking a kext without loading it

A kext imports symbols from the kernel and from other kexts, and the kernel's loader refuses it if one is missing. On Leopard, `kextload -n` links a kext against the running kernel and the kexts it depends on, and stops before loading it. Leopard's kernel is the same xnu version as ours, so a kext that links there finds every symbol it needs in ours too. OpenSMU is checked that way before it goes onto the image ([OpenSMU](../synthesis/opensmu.md)).

For Panther's SCSI family, which stands in for Leopard's unpublished one, the question was the other way round: do Leopard's kexts that use the family find everything they import in Panther's? [scripts/check-family-imports](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-family-imports) `[--skip <folder>]... <family source> <kext>...`, a Python 3 program too, run on the current Mac, reads the family's source for the classes it defines and the methods it implements, demangles every C++ symbol the kexts import, and lists each import from those classes that the source does not define ([D85](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d85), [Disks, CDs and file systems](../system/disks.md)).

### Behaviour

Last, the running systems are compared. `kextstat` on the image against Leopard's list shows which drivers are missing; the IORegistry of a driver under Darwin 9 against the same driver's under Leopard shows whether it found the same hardware and published the same properties; and Leopard's own `system.log` shows which messages Leopard logs as well, which tells the errors of the image from those that come from Apple's own files ([launchd, startup and the system log](../system/startup.md)).

## Where each part is proved

Every part is proved on the iMac where it has the hardware, and QEMU tests what it can.

| Part | QEMU's `mac99` | iMac G5 |
|---|---|---|
| a single-user shell, a console login, Ethernet and SSH, securityd | tested | tested |
| everyday commands | tested | tested |
| the clock, restart and power-off | tested, through OpenPMU | tested, through OpenSMU |
| a clean boot | tested | tested |
| fans and the GPU at idle | no SMU and no ATI GPU | tested |
| disks, CDs, USB disks and `bless` | CDs and USB disks tested | tested, with CDs through a USB drive |
| sound | no codec | tested |
| compilers, Perl, Python, Ruby and Samba | not tested; the same checks ran in a chroot of the image | tested |
| starting from a USB key | the kernel's half: OpenBIOS cannot read USB disks | tested |
| FireWire | not tested | the bus comes up; no device tested |
| Wi-Fi | no Broadcom chip: the kext loads and nothing attaches | tested |
| X11: servers, programs, OpenGL, xdm, and X11 over SSH from the image to itself | tested, on Xvfb, Xephyr, Xnest and Xfake | not tested |
| X11 over SSH, to a Mac with XQuartz | tested, through QEMU's forwarded port | tested, over its Wi-Fi, with a person at the Mac typing in an `xterm` and in Xephyr, and logging in to xdm's Xephyr under `-Y`; Caps Lock, and xdm's Xephyr under `-X`, not tested |
| X11 on the machine's own screen: XDarwin, its keyboard and mouse, `startx`, and xdm, by hand and at boot | tested, on QEMU's framebuffer, USB keyboard and USB mouse | tested, on the GPU's framebuffer, with a USB keyboard and a USB mouse |

## Where to look

- Scripts: [boot-qemu](https://github.com/nyg/PowerDarwin/blob/master/scripts/boot-qemu), [qemu-type](https://github.com/nyg/PowerDarwin/blob/master/scripts/qemu-type), [ssh-root](https://github.com/nyg/PowerDarwin/blob/master/scripts/ssh-root), [check-x11](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-x11), [check-xdarwin](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-xdarwin), [cmp-binaries](https://github.com/nyg/PowerDarwin/blob/master/scripts/cmp-binaries), [cmp-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/cmp-image), [make-book-binaries](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-book-binaries), [cmp-disassembly](https://github.com/nyg/PowerDarwin/blob/master/scripts/cmp-disassembly), [check-family-imports](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-family-imports).
- [docs/binaries-9L30-2.tsv](https://github.com/nyg/PowerDarwin/blob/master/docs/binaries-9L30-2.tsv): every binary of release `9L30-2` against Leopard's.
- [reference/qemu-userland-test/](https://github.com/nyg/PowerDarwin/blob/master/reference/qemu-userland-test/): the screenshots of the first QEMU boots and `kextstat.txt`.
- [Leopard's captures on the iMac](https://github.com/nyg/PowerDarwin/blob/master/reference/imacg5/): what Leopard runs on the iMac.
- Deviations: [D20](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d20), [D39](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d39), [D85](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d85).
