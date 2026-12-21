# PowerDarwin

PowerDarwin is a bootable Darwin 9.8 for PowerPC Macs: the open core of Mac OS X 10.5.8 Leopard (build `9L30`), built from the sources Apple published. Every file on its disk image is built from source by the project or written by its scripts; nothing is copied from Apple's own installation of Leopard. The book, at [nyg.github.io/PowerDarwin](https://nyg.github.io/PowerDarwin/), explains how, from the hardware up.

## Contents

- [What makes it different](#what-makes-it-different)
- [Rules](#rules)
- [Features](#features)
- [Credits](#credits)
- [Supported hardware](#supported-hardware)
- [Build it](#build-it)
- [Install it](#install-it)
  - [In QEMU](#in-qemu)
  - [On a PowerPC Mac](#on-a-powerpc-mac)
  - [On a USB key](#on-a-usb-key)
- [Layout](#layout)
- [Licence](#licence)

## What makes it different

Apple's last bootable Darwin was 8.0.1, in 2005; after that, Apple published sources only. The earlier Darwin 9 builds we know of either target Intel machines or stop before a bootable system. PowerDarwin:

- builds the image from Apple's published sources, at the exact versions of Mac OS X 10.5.8, or, where Apple published none at that version, from another Apple release's source or from code written for PowerDarwin;
- changes those sources as little as possible, and lists every change with its reason in [DEVIATIONS.md](DEVIATIONS.md);
- writes open drivers where Apple's are closed and the system cannot do without them, such as [OpenSMU](docs/src/synthesis/opensmu.md) for the iMac G5's system management unit;
- keeps the scripts that repeat the build.

The rules below give the details.

## Rules

1. **Apple's release, as published.** Projects and versions are those of darwinbuild's `9L30` build list, its file of the release's projects and their versions ([manifest/9L30.tsv](manifest/9L30.tsv)), plus open firmware, with its assembler, for a device whose own is closed. Sources are fetched as published, checked by their SHA-256 ([manifest/9L30.sha256](manifest/9L30.sha256)), and never edited in place. A project changes version only when Apple never published 9L30's version, to build the nearest one it did publish; Apple's own fix from a later release or from another of its projects comes as a patch (rule 2).
2. **The smallest fix, in this order.** Change the build environment; failing that, take Apple's fix from another release or another of its projects; only then write a new patch, as small as possible, with no reformatting or unrelated change. Where the missing part is closed, leave out the feature that needs it, or write an open replacement in `replacements/`.
3. **Every change documented.** Every patch, build-environment workaround and replacement is listed in [DEVIATIONS.md](DEVIATIONS.md). The files that `scripts/make-test-image` writes or edits on the image are listed in the book's [Making the image](docs/src/method/making-the-image.md).
4. **The release's own toolchain.** Builds use `gcc` 5465, `gcc_42` 5531, `cctools` 667.3 and `ld64` 77.1.
5. **Open source only in the image.** The image holds only what is built from open source or written by this repo's scripts: no Apple binary, and no prebuilt binary that a source carries. The build may run on closed tools and read closed headers; the types and constants a closed header defines then compile into the binaries built with it ([D10](DEVIATIONS.md#d10), [D36](DEVIATIONS.md#d36)).

## Features

- Boots to a `login:` prompt on the console, or to a single-user shell with `-v -s`, and takes SSH logins over Ethernet, by key or by password; `passwd` changes passwords, and `sudo` runs commands as root.
- Everyday Unix commands, among them `grep`, `ps`, `less`, `vi`, `nano`, `awk`, `diff`, `patch`, `man`, `tar`, `gzip`, `bzip2`, `zip`, `file`, `lsof`, `top`, `screen`, `curl`, `rsync`, `nc`, `telnet`, `ftp`, `tcpdump`, `dig`, `bc`, `cal`, `crontab`, `xmllint`, `xsltproc`, `info`, `xar`, `security` and `pmset`, and the shells `tcsh`, `zsh` and `ksh`, with syslogd writing `/var/log/system.log`, ntpd keeping the clock, and cron and `periodic` running jobs.
- Delivers mail with Postfix, fetches and files it with fetchmail and procmail, prints with CUPS, and shares and mounts folders over NFS, with the automounter's `/net`.
- Its own compilers, built from source, which build and link C and C++ programs, with Perl, Python, Ruby and Samba.
- Mounts internal partitions, USB disks and CDs as they appear, and `bless` sets the startup disk.
- Starts the iMac G5 from a USB key that holds the image, with nothing taken from its internal disk.
- Reads the clock from the hardware at boot, restarts and powers off, through open drivers for the iMac G5's SMU and QEMU's PMU.
- Plays sound through the built-in audio, drives the fans from the temperature sensors as quietly as Leopard, and keeps the GPU and the north bridge cooler at idle than Leopard does, on the iMac G5 (the fans on the 17-inch model only).
- Joins a WPA2 Wi-Fi network at boot, and `wifi` scans, joins and saves networks, through an open driver and an open firmware for the iMac G5's AirPort Extreme.
- Takes keys from a Bluetooth keyboard paired under Leopard, through the HID mode of the iMac G5's Bluetooth module, with no Bluetooth code.
- X11: XDarwin, which `startx` starts, or xdm at boot once its launchd job is turned on: X.Org's X server that draws on the machine's own screen through IOKit, on the iMac G5 and in QEMU; the X servers Xvfb, Xephyr, Xnest and Xfake, xterm, twm, xdm and X.Org's other programs and fonts, OpenGL drawn in software by Mesa, and X11 programs shown on another computer's screen over SSH.
- Boots cleanly: the network comes up without a 60-second wait, the clock is set at boot, and `/var/log/system.log` holds nothing but what Apple's own files or the missing closed parts cause.

Not yet: WPA3, WPA2 Enterprise and unsecured Wi-Fi networks, Bluetooth beyond a keyboard paired under Leopard, graphics acceleration, sleep, FireWire devices (an open driver brings the bus up), and some of Leopard's commands, such as `dscl`, `codesign` and `mount_smbfs`.

## Credits

- Apple, for publishing Darwin's sources ([apple-oss-distributions](https://github.com/apple-oss-distributions)) and darwinbuild ([macosforge/darwinbuild](https://github.com/macosforge/darwinbuild)), whose `Darwin9` branch builds every project here, unchanged.
- The [Internet Archive](https://web.archive.org/), whose Wayback Machine still serves darwinbuild's Roots, the prebuilt results of Apple's projects, and the opensource.apple.com tarballs that GitHub lacks, and ArchiveBot, whose 2014 crawl of src.macosforge.org holds those Roots.
- Andrew-R, whose [darwinbuild work on Darwin 9 for PowerPC](https://forums.macrumors.com/threads/building-with-darwinbuild-for-darwin9-ppc-in-2026-wip.2485638/) built 102 of its projects on a Leopard PowerPC Mac in 2026.
- [barracuda156](https://github.com/barracuda156) and the [macos-powerpc](https://github.com/macos-powerpc) organisation, who keep darwinbuild and Apple's projects building for PowerPC.
- NetBSD's macppc drivers, [`smu.c`](https://github.com/NetBSD/src/blob/trunk/sys/arch/macppc/dev/smu.c), [`fancontrol.c`](https://github.com/NetBSD/src/blob/trunk/sys/arch/macppc/dev/fancontrol.c) and [`pmu.c`](https://github.com/NetBSD/src/blob/trunk/sys/arch/macppc/dev/pmu.c), whose SMU protocol and fan zones OpenSMU follows, and whose PMU protocol OpenPMU follows, FreeBSD's [`onyx.c`](https://github.com/freebsd/freebsd-src/blob/main/sys/dev/sound/macio/onyx.c), whose codec settings OpenOnyx uses, and Linux's [`smu.c`](https://github.com/torvalds/linux/blob/master/drivers/macintosh/smu.c) and [`windfarm_pm121.c`](https://github.com/torvalds/linux/blob/master/drivers/macintosh/windfarm_pm121.c), read for facts about the SMU and the fans.
- X.Org's [xorg-server 1.4.2](https://www.x.org/releases/individual/xserver/), whose XDarwin, the X server of its `hw/darwin` by Torrey T. Lyons, with code of Apple, Kaleb S. Keithley, Eric Sunshine, The Open Group and The XFree86 Project, is in `replacements/XDarwin` with its notices.
- X.Org's [xf86-video-ati](https://gitlab.freedesktop.org/xorg/driver/xf86-video-ati), whose clock-gating sequence for ATI's RV350 family OpenRadeonPM follows, and Linux's [`radeonfb`](https://github.com/torvalds/linux/tree/master/drivers/video/fbdev/aty), read for facts about the same chips.
- The 1394 Open Host Controller Interface specification and FreeBSD's [`fwohci.c`](https://github.com/freebsd/freebsd-src/blob/main/sys/dev/firewire/fwohci.c), from which OpenFWOHCI takes its registers and DMA model, and Linux's [`firewire-ohci`](https://github.com/torvalds/linux/blob/master/drivers/firewire/ohci.c), read for facts about the same controllers.
- FreeBSD's [`bhnd`](https://github.com/freebsd/freebsd-src/tree/main/sys/dev/bhnd) and [`bwn`](https://github.com/freebsd/freebsd-src/tree/main/sys/dev/bwn) drivers, whose code OpenBCM43's chip side follows, and Linux's [`b43`](https://github.com/torvalds/linux/tree/master/drivers/net/wireless/broadcom/b43) and [`ssb`](https://github.com/torvalds/linux/tree/master/drivers/ssb), read for single facts about the same chips.
- [OpenFWWF](https://github.com/fullstory/openfwwf), by Lorenzo Nava and Francesco Gringoli of the University of Brescia, with code by Michael Büsch, the open firmware that the iMac G5's Wi-Fi chip runs, and Michael Büsch's [b43-tools](https://github.com/mbuesch/b43-tools), whose assembler builds it.
- [PureDarwin](https://github.com/PureDarwin/PureDarwin), which built bootable Darwin 9 systems for Intel machines.
- [QEMU](https://www.qemu.org/) and [OpenBIOS](https://github.com/openbios/openbios), whose `mac99` machine tests each image before it reaches a real Mac.

## Supported hardware

- iMac G5 (iSight), `PowerMac12,1`.
- QEMU `mac99`.

[hardware/](hardware/README.md) has a page per machine, with the drivers it needs and which of them are closed, and says how to [add another Mac](hardware/README.md#adding-your-mac).

## Build it

PowerDarwin is built on a PowerPC Mac running Leopard 10.5.8 with Xcode 3.1.4. Leopard cannot reach GitHub over TLS, so a current computer first downloads everything into one file, the kit. The build takes about 14 hours on an iMac G5 and needs 40 GB free. An Intel Mac running Leopard 10.5.8 with Xcode 3.1.4 and Rosetta can build it too, the same way, and so can a Leopard guest under KVM on an Intel PC with Linux: such a guest built it in about 9 hours on a quad-core laptop, where the guest's securityd crashed seven times and a step had to be stopped and run again each time. Its image differs from the iMac's in build dates and times and in what the Intel-hosted compiler writes ([darwinbuild and the build machine](https://nyg.github.io/PowerDarwin/method/darwinbuild.html#on-an-intel-mac)).

1. On a current computer, macOS or Linux, with `git`, `curl` and Java 6 or later, clone this repo and run `scripts/download-kit`. It checks every file against its SHA-256 and packs them into `PowerDarwin-kit.tar`, about 2.2 GB. If a download fails, run it again: it keeps what it has.
2. Install Xcode 3.1.4, `xcode314_2809_developerdvd.dmg` from [Apple's developer downloads](https://developer.apple.com/download/all/), on the PowerPC Mac.
3. Copy the kit to the PowerPC Mac, on a USB key or over HTTP (`python3 -m http.server` on the current computer, `curl -O` on the Mac).
4. On the PowerPC Mac, set Computer sleep to Never in Energy Saver, then run `tar -xf PowerDarwin-kit.tar`, `cd PowerDarwin` and `sudo scripts/build-image`. It builds every project in the order of [manifest/build-order](manifest/build-order), makes the image, `/private/var/tmp/PowerDarwin.dmg`, and checks every file on it. If a build fails, it stops; run it again to go on from there. For an image without X11, run `sudo scripts/build-image --without-x11`: it builds none of X11's six projects, which take about 2 hours 30 minutes on an iMac G5, and makes the image without X11. Run later without the option, it builds them and makes the image with X11. Once the image is built, `sudo scripts/build-image --rest` builds 89 more projects of Apple's list in the same build folder, those of [manifest/build-order-rest](manifest/build-order-rest), which are on no image.

The book's Method chapters explain each script, and how to build one project at a time.

## Install it

Each [release](https://github.com/nyg/PowerDarwin/releases) has the image, `PowerDarwin-<name>.img.gz`, a raw disk, gzipped; `PowerDarwin-<name>-source.tar`, the source of every binary on it; and `SHA256SUMS`. Check and unpack them with `shasum -a 256 -c SHA256SUMS` and `gunzip PowerDarwin-<name>.img.gz`. Release `9L30-1` predates `configure-image` and holds no `sudo`, so the steps below refuse it: install it with the scripts and README of [its own tag](https://github.com/nyg/PowerDarwin/tree/9L30-1).

### In QEMU

A new image has no account to log in with, and root has no password. Set the image up first, with a clone of this repo, on a Mac, under current macOS or Leopard, or on Linux, whose kernel needs its `hfsplus` module:

```sh
sudo scripts/configure-image --image=PowerDarwin-<name>.img --user=<name> --authorized-keys=$HOME/.ssh/id_rsa.pub
```

It makes an administrator account, asks for its password, puts the file's RSA and DSA keys into its `authorized_keys` and turns SSH on, with logins by password off; the account runs commands as root with `sudo`. `--host-name=<name>` sets the host name, `--password-login` lets SSH take passwords, and `--host-keys=<folder>` reuses the SSH host keys of an earlier install. The image's OpenSSH 5.1 reads RSA and DSA keys only.

Then, with QEMU's `qemu-system-ppc`, on macOS or Linux, run `scripts/boot-qemu PowerDarwin-<name>.img -v`. The guest's SSH port is port 2222 of `127.0.0.1`:

```sh
ssh -p 2222 -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=+ssh-rsa -o KexAlgorithms=+diffie-hellman-group14-sha1 <name>@127.0.0.1
```

### On a PowerPC Mac

From Leopard, with a clone of this repo, run `sudo scripts/install-image --image=PowerDarwin-<name>.img`. It puts PowerDarwin on a new partition taken from a Journaled HFS+ volume, Leopard's own included, on an existing partition or on a whole disk; asks for the time zone, the NTP server, the administrator account's name and password, the host name, a file of SSH public keys and whether SSH takes passwords; and shows what it will do before it changes anything. It sets the system up as `configure-image` does above, and turns SSH on only if a key or a password can log in. With `--without-x11`, it leaves X11 out of the installed system. Hold Option at power-on to start PowerDarwin; `sudo bless --mount /Volumes/<Leopard volume> --setOF` and `sudo reboot` go back to Leopard.

### On a USB key

The same image, written whole onto a USB key of at least 2 GB, starts an iMac G5 with nothing taken from its internal disk. Set it up with `configure-image` first, as for QEMU. Writing it erases everything on the key.

On macOS, find the key's disk number with `diskutil list external physical`, then, for `disk4`:

```sh
diskutil unmountDisk /dev/disk4
sudo dd if=PowerDarwin-<name>.img of=/dev/rdisk4 bs=1m
diskutil eject /dev/disk4
```

On Linux, find the key's device with `lsblk`, then, for `/dev/sdb`:

```sh
sudo dd if=PowerDarwin-<name>.img of=/dev/sdb bs=1M conv=fsync
```

Plug the key into one of the Mac's own USB ports, with no other USB disk or drive plugged in, and hold Command-Option-O-F at power-on. At Open Firmware's `0 >` prompt, type `boot ud:2,\\:tbxi`: `ud` is the firmware's name for the first USB disk it found, and `2` the key's HFS+ partition. The Startup Manager does not list the key. Log in with the account `configure-image` made; `sudo reboot` returns to the Mac's usual startup disk.

## Layout

- `manifest/`: project versions, their source, the hashes of the fetched tarballs and Roots, darwinbuild's build lists in `plists/`, `build-order`, the builds and build-environment steps in the order `build-image` runs them, `build-order-rest`, the same for the projects that are on no image, and `x11-projects`, X11's six projects, which `build-image`, `make-test-image` and `install-image` leave out with `--without-x11`.
- `patches/<project>-<version>/`: one patch file per fix.
- `env/`: build-environment workarounds, each with the error it fixes.
- `replacements/`: open code that stands in for a closed part of Leopard.
- `LICENSES/`: the texts of the licences that the patches and the copied files are under.
- `scripts/`: the four that build, install and set up PowerDarwin (`download-kit`, `build-image`, `install-image`, `configure-image`); fetching, staging and building (`fetch-sources`, `fetch-roots`, `wayback-fetch`, `check-sha256`, `resolve-buildlist`, `stage-sources`, `stage-roots`, `prepare-buildroot`, `latest-root`, `run-darwinbuild`, `assemble-openfwwf`), making, checking and publishing the image (`make-test-image`, `collect-notices`, `check-image`, `cmp-binaries`, `cmp-image`, `cmp-disassembly`, `check-family-imports`, `make-release`, `publish-release`), running it (`boot-qemu`, `qemu-type`, `ssh-root`, `check-x11`, `check-xdarwin`), and the book's generated pages (`make-book-indexes`, `make-book-binaries`). The book's Method chapters explain each one.
- `hardware/`: one page per machine, with the drivers it needs.
- `reference/`: listings and logs from Leopard, against which the image is compared, and a description of Andrew-R's darwinbuild patch.
- `docs/`: the book, an mdBook.
- `worker/`: a Cloudflare Worker that passes the book's page views on to GoatCounter. Cloudflare keeps a log of the Worker's requests, each with the page's path, title and referrer.
- [DEVIATIONS.md](DEVIATIONS.md): every change from Apple's sources and build.
- [RESOURCES.md](RESOURCES.md): other people's work, tools, and where Apple's sources and binaries live.
- [AGENTS.md](AGENTS.md): a guide for coding agents working in this repo.

To build the book on a current computer, install [mdBook](https://github.com/rust-lang/mdBook) and [mdbook-mermaid](https://github.com/badboy/mdbook-mermaid), at the versions that [the Book workflow](.github/workflows/book.yml) names, then run `mdbook-mermaid install docs`, `scripts/make-book-indexes`, `scripts/make-book-binaries` and `mdbook serve docs`. Two of the scripts that run the image need a tool of the current computer: `scripts/ssh-root` is an `expect` script, and `expect` comes with macOS and as a package of that name on Linux; `scripts/qemu-type` converts its screenshots with `sips`, which only macOS has.

## Licence

What this project writes is under the MIT licence, in [LICENSE](LICENSE), unless a file or its folder says otherwise. Each patch is under the licence of the files it changes, the APSL 2.0 for most of Apple's projects. The image holds the licences and notices of every project built in `/usr/share/doc/PowerDarwin`, and each release holds the source of every binary on it. The book's [What the licences ask](docs/src/method/making-the-image.md#what-the-licences-ask) gives the details.

PowerDarwin is not affiliated with, endorsed or sponsored by Apple Inc. Apple, Mac, Mac OS, iMac and Power Mac are trademarks of Apple Inc., and PowerPC is a trademark of IBM; the other names belong to their owners.
