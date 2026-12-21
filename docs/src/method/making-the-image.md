# Making the image

## What you will learn

- What the test image is: a disk image with an Apple Partition Map and one HFS+ volume, made by one script on the build machine.
- In which order the script fills it: the userland, the kernel, the headers, the drivers and BootX, each from the latest Root of its project.
- Which files it removes, which it writes or edits, and why each is needed.
- Why a new image has no account to log in with, and root no password.
- How it makes the driver cache and blesses the volume, so that Open Firmware can start it.
- How every other file on the image is checked against the project's builds, and how the image reaches QEMU and the test Mac, an iMac G5 (`PowerMac12,1`).
- How `install-image` puts the image onto a partition of a PowerPC Mac and sets its time zone and NTP server, and how `configure-image`, there or on a raw image for QEMU, makes an administrator account and sets up SSH.
- How both scripts leave X11 out, and why the two ways end in the same system.
- How it keeps only PowerPC code on the image, and what it does differently on an Intel build machine.
- How a release image differs from a test image, and what a release holds beside it: its source, its licences and notices, and checksums.

## One script

The image is made by [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image), run on the build machine itself, not over SSH from the current Mac as the staging scripts are, after the builds a test needs. It reads the latest Roots from the build folder, `~/9L30/Roots`, or the one given as `--folder=<path>`, and writes the image to `/private/var/tmp/PowerDarwin.dmg`. `--ntp-server=<host>` and `--time-zone=<zone>` choose two of the files it writes (below), `--release=<name>` makes a release image instead of a test image ([Releases](#releases)), and `--without-x11` an image without X11 ([Without X11](#without-x11)). Everything it does is in that file, about 310 lines of shell, and in the script it takes from the repo, [scripts/collect-notices](https://github.com/nyg/PowerDarwin/blob/master/scripts/collect-notices), which it runs, so that what goes into an image is in the repo, beside the test that used it. [scripts/build-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/build-image) runs it once every project is built ([darwinbuild and the build machine](darwinbuild.md)).

```mermaid
flowchart TD
    A["create a 1,600 MB image:<br/>Apple Partition Map, HFS+"] --> C["copy the latest Root<br/>of each userland project"]
    C --> D["copy the Roots of<br/>xnu and kext_tools"]
    D --> D2["copy the headers of the header<br/>projects and CarbonHeaders 18.1"]
    D2 --> E["remove what must not<br/>be on the image"]
    E --> F["copy the drivers of<br/>each kext project's Root"]
    F --> G["remove plug-ins that<br/>cannot load"]
    G --> H["copy BootX"]
    H --> I["write or edit files"]
    I --> T["remove every<br/>Intel slice"]
    T --> I2["write the licences<br/>and notices"]
    I2 --> J["make the driver cache<br/>with our kextcache"]
    J --> K["bless the volume"]
    K --> K2["fill the free space<br/>with zeros"]
    K2 --> L["convert to a raw image"]
```

## The disk image

```sh
hdiutil create -size 1600m -layout SPUD -fs HFS+J -volname PowerDarwin $image.dmg
hdiutil attach -owners on -nobrowse -mountpoint $mount $image.dmg
```

`hdiutil` is Leopard's tool for disk images. `-layout SPUD` gives the image an Apple Partition Map with a single partition, the partition table that Open Firmware reads on PowerPC Macs ([the boot chain](../background/boot-chain.md)). `-fs HFS+J` formats that partition as journaled HFS+, the file system of Mac OS X, and names the volume `PowerDarwin`. The image holds 1,600 MB, which fits the iMac's 2.1 GB `Darwin9` partition.

`-owners on` matters. It makes Leopard honour the owners of the files on the image's volume, which it may otherwise ignore on a disk it did not start from. A system volume needs the real owners: `/etc/master.passwd` must belong to root, and launchctl skips a job file that root does not own (`Dubious ownership on file (skipping)`). With owners on, the owner and group of every file are kept as the Roots record them.

## Filling it

### The userland

The script copies, with `ditto`, which keeps owners, modes and links:

1. The latest Root of each project of its `userland_projects` list, in order: first the 18 that, with Libsystem, launchd and CF, fill the folder of a chroot test ([How testing is done](testing.md)), Libm, dyld, bash, ncurses, libiconv, libgcc, bsm, libutil, libedit, file_cmds, shell_cmds, diskdev_cmds, IOKitUser, ICU, objc4, autozone, libstdcxx and zlib; then Libsystem, launchd, files, pam, system_cmds, CF, Security, configd, DirectoryService, OpenSSH, ntp, securityd, bless and others; then Csu, SystemStubs, cctools, ld64, gcc, gcc_42, gcc_select, gnumake, perl, expat, libffi, python, ruby and samba; then DarwinTools, for `sw_vers` ([D121](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d121)); then gnuzip, awk, gnutar, file, lsof, top and curl, everyday tools; then bzip2, gnudiff, patch_cmds, groff, man, netcat, remote_cmds, cron, bind9, rsync, zip, screen and nano, more of them, and developer_cmds, with `hexdump`, `od` and `ctags`; then sudo; then bc, misc_cmds, basic_cmds, mail_cmds, lukemftp, libpcap, tcpdump, crontabs, doc_cmds, tcsh, zsh and ksh, more of Leopard's commands and its other shells ([Everyday commands](../system/commands.md)); then srm, cscope, diffstat, cxxfilt, enscript, procmail, uucp, texinfo, lukemftpd, portmap, NFS, gpt, pdisk, disklabel, security_crlrefresh, security_certtool, SecurityTool, fetchmail, postfix, tidy, libxml2, libxslt, xar, cups, PowerManagement and autofs, the rest of Leopard's commands that build from open source, with its mail, printing and NFS ([Mail, printing, NFS and FTP](../system/mail-printing-nfs.md)); then OpenBCM43 and openfwwf, the Wi-Fi driver with its command and its launchd job, and the firmware ([D129](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d129), [D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130)); and last X11proto, X11misc, X11libs, X11server, X11apps and X11fonts, X11's headers, build tools, libraries, servers, programs and fonts, in `/usr/X11` ([X11](../system/x11.md)), 150 in all, or 144 with `--without-x11`, which leaves the six out ([Without X11](#without-x11)). OpenBCM43 is in this list and not in the drivers' because its Root holds a command and a job beside the kext. libtelnet, whose static library `telnet` links, is built but left out, as Leopard ships no `libtelnet.a`. A later Root replaces a file that an earlier one put there.
2. The latest Roots of `xnu`, which holds the kernel, `/mach_kernel`, and its `System.kext`, and of `kext_tools`, which holds `kextd`, `kextload` and `kextcache`.

"Latest" means the Root of the highest version and, in that version, with the highest `~N` ([darwinbuild and the build machine](darwinbuild.md)), found by [scripts/latest-root](https://github.com/nyg/PowerDarwin/blob/master/scripts/latest-root), as in the other scripts. The image therefore always holds the last build of each project, and the test's record, which is not published, says which that was.

### The headers

A compiler on the image needs the headers of every library it links ([Compilers, Perl, Python and Ruby](../system/compilers-and-languages.md)). For each project of its `header_projects` list, the script copies only the `usr/include` folder of the latest Root: Libc_headers, architecture, Librpcsvc, Libsyscall, Libinfo, Libm, libdyld, launchd_libs, CommonCrypto, removefile, copyfile, Libnotify, bsm, mDNSResponder, cctools_ofiles and objc4, 16 in all. Their libraries, where they have any, are on the image already, as parts of libSystem or from the Roots of the userland projects.

CarbonHeaders has no 9L30 source, so the script installs CarbonHeaders 18.1, of Mac OS X 10.6, from its staged source with the project's own Makefile ([D111](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d111)):

```sh
make -s -C $sources/CarbonHeaders-18.1 install DSTROOT=$carbon KERNEL_SYLINKS= DO_CARBON_CORE_FILES=install_carbon_core_headers
```

It copies the nine headers this installs into `/usr/include`, and `MacTypes.h` again into a `CarbonCore.framework` inside an otherwise empty `CoreServices.framework`, with the `Versions/Current` links a framework has, where CF's `CFBase.h` includes it ([D16](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d16)).

### What it removes

Then the script removes what a Root installs and the image must not hold:

| Removed | What it is | Why |
|---|---|---|
| `/mach_kernel.ctfsys` | a copy of the kernel, into which xnu's `makedefs/MakeInc.rule` merges the type data, in CTF, that dtrace reads; the build environment has no `ctfconvert` to make that data ([Booting](../system/booting.md#what-is-missing)) | not booted, and dtrace is not built |
| `/usr/local/lib/SystemConfiguration` | static libraries from configd's plug-ins project | only configd's build links them |
| `/AppleInternal` | headers some Roots install there for other builds, such as Cyrus SASL's ([D78](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d78)) | only builds use them |
| `com.apple.DirectoryServicesInstallDaemon.plist` | an installer's job with the same label as DirectoryService's own | launchd refuses the second (`com.apple.DirectoryServices: Already loaded`); Leopard's installed system has no such job |
| `CM4040.kext`, `CRYPTOCardPCCard.kext`, `SCR24X_Apple_Driver.kext`, the bundles in `/usr/libexec/SmartCardServices/drivers` and `/Library/Application Support/Mozilla` | vendors' smart-card reader drivers and `pkcs11.shlb`, prebuilt in SmartCardServices' source | rule 5: prebuilt binaries |
| `/usr/lib/libncurses.5.dylib` | an Apple binary from 2006, prebuilt in ncurses' source | rule 5 |
| `/usr/share/misc/bootblockdata` | 68k boot blocks, prebuilt in bless' source ([D91](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d91)) | rule 5 |
| `/Developer` | Xcode's folder, where some of the toolchain's Roots install documentation | not part of the system |
| `wininst-*.exe` in Python's `distutils` | Windows programs, prebuilt in Python's source, from which `distutils` makes Windows installers | rule 5 |
| On an Intel build machine, the folders `i386` of `/usr/include/mach`, `pexpert` and `libkern`, of Kernel.framework's and System.framework's headers and of IOKit.framework's, libstdc++'s `i686-apple-darwin8` and `i686-apple-darwin9` headers, and all of `/usr/include/i386` but `_limits.h` and `limits.h` | the Intel machine headers that xnu and libstdcxx install for the build environment's Intel slices ([D163](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d163)) | a PowerPC build installs none of them ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)) |
| On an Intel build machine, `/usr/share/man/man3/log.s` | a source file of Libm, which its Xcode project's man page phase installs from its Intel build ([D163](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d163)) | a PowerPC build installs no such file |

### The drivers

For each project of its `kext_projects` list, from IOPCIFamily to OpenSMU, OpenPMU and OpenOnyx, the script copies only the `System/Library/Extensions` folder of the latest Root, the kexts, and leaves out the headers and tools a driver's Root may also hold. Then it removes three plug-ins that cannot work on the image: the `AOAHALPlugin.bundle` among IOAudioFamily.kext's plug-ins, which only the closed CoreAudio loads ([D89](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d89)), and AppleOnboardAudio.kext's `AppleOnyxAudio.kext` and `AppleToonieAudio.kext`, codec drivers that Apple published only as empty stubs; OpenOnyx drives the iMac's codec instead ([D94](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d94)).

Last, it copies the BootX Root, which holds the boot loader in two forms in `/usr/standalone/ppc`: `bootx.xcoff` and `bootx.bootinfo`, the form Open Firmware loads.

## The files it writes

Twenty-four files on the image, the font caches, and those of the folder `/usr/share/doc/PowerDarwin`, come from no Root: the script writes them, or edits a file a Root installed. A test image made from a build folder that holds `root-password.hash` has two more, `/etc/master.passwd` and root's record in the local directory. An image made with `--without-x11` has neither `/etc/pam.d/xdm` nor the font caches, and its `/etc/sshd_config` is OpenSSH's own, so 22 of the 24 ([Without X11](#without-x11)).

| File | What the script does | Why |
|---|---|---|
| `/Library/Preferences/SystemConfiguration/com.apple.Boot.plist` | writes it, naming `mach_kernel` with empty kernel flags | BootX reads it to find the kernel and its arguments |
| `/System/Library/Extensions.mkext` | makes it with our kextcache (below) | the driver cache BootX loads with the kernel |
| `/etc/master.passwd` | in a test image only, writes the test password's hash into root's entry | a test image boots with a password the tests know |
| `/System/Library/LaunchDaemons/com.apple.getty.plist` | copies it from system_cmds' source, whose job runs `/usr/libexec/getty std.9600 console` | launchd's job for getty on the console; Apple installs it only on embedded systems, and Leopard's console login, loginwindow, is closed |
| `/var/db/dslocal/nodes/Default/users/root.plist` | in a test image only, writes the same hash into root's record | DirectoryService's local directory, which checks SSH logins |
| `/etc/ntp.conf` | writes `server` and the host of `--ntp-server`, by default the build machine's own NTP server, the first in its `/etc/ntp.conf`, or else `time.apple.com`, which a release image always has | as Leopard's Date & Time preferences do |
| `/var/db/dyld/shared_region_roots/Darwin.paths` | lists `/bin/sh`, `/bin/bash`, configd, DirectoryService and sshd | dyld's shared cache needs a list of programs; Leopard's lists name closed packages |
| `/etc/rc.common`, `/etc/hostconfig` | copies them from launchd's source | SystemStarter's target installs them, and it is not built ([D21](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d21)); `rc.audit` reads `rc.common` at boot |
| `/System/Library/CoreServices/SystemVersion.plist` | writes `Darwin`, `9.8`, `9L30` | launchctl reads it at boot and sets the kernel's `kern.osversion` from it, and `sw_vers` prints it; no project the image is built from installs it, as DarwinTools' own is Darwin 8.0's and is not built ([D121](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d121)) |
| `/Library/Preferences/SystemConfiguration/autodiskmount.plist` | sets `AutomountDisksWithoutUserLogin` | DiskArbitration mounts removable disks only for a console user, whom only loginwindow registers; Apple's servers set the same |
| `/usr/bin/dsymutil` | writes a script that exits 0 | gcc runs `dsymutil` after a one-step `-g` build, as `configure` scripts make, and Apple's is closed ([D112](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d112)) |
| Nine headers in `/usr/include`, and `MacTypes.h` in `CarbonCore.framework` | installs them from CarbonHeaders 18.1 (above) | CarbonHeaders' 9L30 version has no source ([D111](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d111)) |
| `/etc/smb.conf` | writes one share, `Shared`, of `/Users/Shared`, with `tdbsam` passwords, `opendirectory = no` and `use spnego = no` | passwords that `smbpasswd` sets, and a login that today's Mac clients can complete ([D113](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d113), [Samba](../system/samba.md)) |
| `/System/Library/LaunchDaemons/smbd.plist` | sets `Disabled` to false | as turning on file sharing does; the script also removes `com.apple.smb.server.preferences.plist`, whose job would unload smbd ([D113](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d113)) |
| `/etc/sshd_config`, with X11 | sets `X11Forwarding yes` in place of Apple's commented-out `#X11Forwarding no`, and stops if that line is not there | `ssh -X` and `ssh -Y` then show the image's X programs on the client's screen ([X11](../system/x11.md)) |
| `/etc/pam.d/xdm`, with X11 | writes the image's `pam.d/login` under an `# xdm:` heading | xdm checks passwords through PAM, with the service name `xdm` ([D140](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d140)); with no file of that name, PAM reads `pam.d/other`, which refuses every login |
| The font caches in `/usr/X11/var/cache/fontconfig`, with X11 | runs `fc-cache -s` in a chroot of the image | fontconfig reads its fonts' names from them instead of opening every font file; X11fonts' build deletes the caches it makes |
| `/usr/share/doc/PowerDarwin/` | writes `NOTICE`, copies the APSL 2.0 and 1.1 and the Apache License 2.0 from the repo's `LICENSES/` into `licenses/`, and writes into `notices/` one file per project that has a Root in the build folder, with `collect-notices` (below), but those of `manifest/build-order-rest`, which are on no image, and the six of X11 in an image without it | the licences ask that binaries come with their texts and notices, and the APSL with a notice saying where the source is ([Releases](#releases)) |

It also gives the volume's root folder to root and the group admin, writable by both, with the sticky bit, as on Leopard: `hdiutil` gives it to the user who makes the image. The nine CarbonHeaders headers go to root the same way, as `make` installs them as that user. It makes `/Users/Shared`, writable by everyone with the sticky bit, as on Leopard, and replaces the link `/etc/localtime`, which system_cmds points at US/Pacific, with a link to the zone of `--time-zone`, by default the build machine's own, UTC in a release image, or UTC if the image has no such zone ([The clock, restart and power-off](../system/clock-and-power.md)).

### Accounts

An image has no account to log in with. Root's entry keeps the `*` the `files` project gives it, in `/etc/master.passwd` and in the local directory, and no password matches it; the other entries are those of system daemons, which log in to nothing. OpenSSH's `ssh.plist` stays `Disabled`, as Apple installs it, and the image holds no SSH host key, since it is restored onto more than one machine. So a new image takes no login at all, on the console or over SSH, until [configure-image](#setting-it-up) makes an administrator account, as Leopard's installer does, before its first boot ([D124](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d124)). Once the image runs, `passwd` changes a password, through OpenDirectory and DirectoryService, as on Leopard ([D44](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d44)), and the administrator runs commands as root with `sudo`.

A test image takes root's password from the build machine: the script reads a DES hash, the old Unix form that `/etc/master.passwd` and DirectoryService both accept, from `root-password.hash` in the build folder, made there with `openssl passwd -crypt -stdin`, and writes it into root's entry in both. The file is outside the repo, and so is the password: anyone rebuilding the image makes their own. A release image ignores the file, and so does a build folder without it.

### Some of the reasons in detail

`com.apple.getty.plist` is a launchd job that system_cmds' source carries for Apple's embedded systems. Leopard's console shows loginwindow's graphical login, which is closed, so the image needs getty's text login instead ([Logins, accounts and passwords](../system/accounts.md)). xdm's launchd job, which X11apps installs turned off, shows xdm's graphical login over it once turned on ([X11](../system/x11.md#xdm-at-boot)).

`Darwin.paths` is there because dyld asks for a shared cache, one file holding the system's libraries already linked, whenever a program starts without one. launchd then runs `update_dyld_shared_cache`, which reads the folder `/var/db/dyld/shared_region_roots/` for lists of programs whose libraries to put in the cache. On Leopard that folder lists closed packages, such as Finder and Safari. Without the folder, the tool failed with `/var/db/dyld/shared_region_roots/ does not exist` and launchd started it again every few seconds; with the folder empty, it makes no cache (`no entries found in shared_region_roots`). With `Darwin.paths`, dyld builds a 14 MB cache once, at the first boot ([libSystem, dyld and CoreFoundation](../system/libsystem.md)).

`autodiskmount.plist` is needed because DiskArbitration waits for a console user before it mounts removable or external disks, and the image has no loginwindow to register one. The setting, which Apple uses on servers, lifts that wait ([Disks, CDs and file systems](../system/disks.md)).

## Only PowerPC code

The script then removes every Intel slice from the image ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)). It finds every Mach-O file and archive on the volume by the first bytes of the file, and lists the slices of each with `lipo -info`, one file at a time, since `lipo -info` stops at the first of several files that is not Mach-O. From each fat file that holds `i386` or `x86_64` it removes those slices with `lipo -remove` and writes what is left back into the same file, which so keeps its owner, mode, set-user-ID bit, flags and hard links. A fat file left with one slice stays a fat file, as `lipo -create` makes it, since several builds make such files on purpose, such as gcc's for its compilers. The exception is the seven programs listed in `env/intel/thin-files`, from bash, gnumake, procmail and dyld: an Intel build machine builds them with an Intel slice, which a PowerPC build machine does not, and there the compiler writes them thin, so the script keeps their PowerPC slice as a thin file. Then it fails if any file still names `i386` or `x86_64` among its slices.

On a PowerPC build machine, only Python's 62 extension modules hold an Intel slice: Python's build gives them `ppc7400 ppc64 i386`, while Python itself has `ppc7400 ppc64`.

## On an Intel build machine

On an Intel build machine ([darwinbuild and the build machine](darwinbuild.md#on-an-intel-mac)), the Roots of the libraries that the build environment's Intel programs load, and those of the compilers, hold an `i386` slice beside the PowerPC ones ([D164](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d164)). The script differs there in three ways ([D163](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d163)).

It removes the Intel machine headers that xnu and libstdcxx install for the build environment's Intel slices, and `/usr/share/man/man3/log.s`, which Libm installs from its Intel build ([What it removes](#what-it-removes)). It also removes the two `-arch i386` from the compiler options that `/usr/bin/bashbug` quotes in its reports, since bash is built with an Intel slice there.

`fc-cache` is a PowerPC program there, since X11 is built for `ppc` alone. Before running it in the chroot of the image, the script copies the build environment's Rosetta into the image, since the kernel looks the handler's path up inside the chroot. After `fc-cache`, it removes Rosetta from the image again; if the script stops in between, its exit removes it. The caches are those a PowerPC Mac writes: fontconfig names them after the size of its own structures, which on a PowerPC Mac happen to match those of its `m68k` entry, so they end in `-m68k.cache-2`, as on the iMac. Rosetta's `translate` is an Intel program, which loads the Intel slices of the image's libraries, such as libstdc++'s, so the Intel slices go only after `fc-cache` ([Only PowerPC code](#only-powerpc-code)).

At the end, the volume can stay busy for a while after Rosetta has run in it, with no program holding it open, so the script tries to detach the image for a minute, then forces it.

## The driver cache

```sh
sudo "$(latest kext_tools)/usr/sbin/kextcache" -a ppc -l -m $mount/System/Library/Extensions.mkext $mount/System/Library/Extensions
```

BootX loads the kernel and one file of drivers, the driver cache, before the kernel can read the disk itself ([the boot chain](../background/boot-chain.md)). The script makes it with our own kextcache, from the latest kext_tools Root, run on the build machine. `-a ppc` keeps only the PowerPC code of each kext; `-l` takes only the kexts whose `OSBundleRequired` says they are needed to boot from a local disk; `-m` writes them into one mkext file. A kext that only loads later, such as the graphics drivers, which IOGraphics marks `Safe Boot`, stays out of the cache and is loaded from `/System/Library/Extensions` when it is needed; Leopard's own cache leaves them out the same way.

Our kextcache was checked against Apple's: run on Leopard's own drivers, it made a cache of their 168 kexts byte for byte the same as Apple's, 6,140,776 bytes.

## Blessing

```sh
sudo bless --folder $mount/System/Library/CoreServices --bootinfo $mount/usr/standalone/ppc/bootx.bootinfo
```

Open Firmware usually finds the boot loader without a path. The volume header names one folder as the blessed folder, and Open Firmware looks there for a file whose HFS type is `tbxi`. `bless --folder` records `/System/Library/CoreServices` in the volume header, and `--bootinfo` copies our `bootx.bootinfo` into it as `BootX`, with type `tbxi` and creator `chrp`. The script then prints the file's type and creator and the blessed folder, as a check. The `bless` run here is the build machine's, Leopard's own tool: it only writes the volume header and copies our file, and nothing of it goes onto the image.

## Checking every file

Rule 5 says that the image holds only what the project builds or its scripts write ([The rules](rules.md)). [scripts/check-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-image) proves it for an image. Like `make-test-image`, it runs on the build machine itself, where the image and the Roots are:

```text
check-image <image.dmg> <build folder> [project...]
```

1. It mounts the image read-only.
2. It computes the MD5 of every file in the latest Root of each project named, or, if none is named, of every project in the build folder's `Roots/` but those of `manifest/build-order-rest`, which are on no image, and of each fat file there once its Intel slices are removed as `make-test-image` removes them, or once its one PowerPC slice is taken out as a thin file, and of bash's `bashbug` without `-arch i386`. Those are the known files.
3. It computes the MD5 of every file on the image.
4. It prints how many files the image holds, and the path of each whose MD5 is not among the known ones.
5. If the image has `/usr/X11`, it lists each program and library there that links a library the image lacks, such as a closed framework, and fails if there is one. It looks each library up with `chroot` into the image, so that a symbolic link resolves on the image and not on the build machine, whose Leopard has a `/usr/X11` of its own.
6. If the image has `/usr/X11`, it lists each symbolic link there that leads to no file on the image, or into `/private/var/tmp` or `/tmp`, where builds put their files, and fails if there is one. It follows each link with `chroot` into the image too.

The check compares contents, not names. A file from Leopard at the same path as ours would have a name the Roots know and a content they do not, and would be listed. Since `Roots/<project>/` holds only Roots that darwinbuild built here, and the downloaded Roots stay packed in `Roots/.DownloadCache/`, a file that passes is in the Root of one of our builds. That shows that nothing on the image comes from outside the builds, not that each file was compiled: a prebuilt binary that a source carries would pass, and only `make-test-image`'s `rm` lines keep those off.

The only files it may list are those of the table above: 24, the font caches, and those of `/usr/share/doc/PowerDarwin`, with two more in a test image with the test password, and 22 and no font cache in an image without X11. A release image of 29,596 files passed it so; the image with the Wi-Fi driver and its firmware held 29,606 files, and the check again found only those that `make-test-image` writes and the documents ([OpenBCM43: Wi-Fi](../synthesis/openbcm43.md#the-build)), as it did on the test image with X11 and XDarwin, of 37,627 files ([X11](../system/x11.md#the-image)).

## From the image to the machines

Before it detaches the image, the script fills the volume's free space with zeros: `dd` writes one file of zeros until the volume is full, and the script removes it. The files it removed from the Roots (above) are gone from the volume's catalog, but their blocks are still on the disk until something overwrites them, and a raw copy of the disk would carry them, prebuilt Apple binaries among them, which rule 5 keeps out of the image. Zeros also compress far better.

The script ends by converting the image:

```sh
hdiutil convert $image.dmg -format UDTO -o $image
gzip -1 -c $image.cdr > $image.cdr.gz
```

`-format UDTO` writes a raw copy of every sector, with no disk-image structure around it, as `PowerDarwin.cdr`. That is the form QEMU reads: the compressed copy is moved to the current Mac, unpacked there, and given to [scripts/boot-qemu](https://github.com/nyg/PowerDarwin/blob/master/scripts/boot-qemu) as a raw disk.

The iMac gets the `.dmg` itself. Leopard, on one partition of the iMac's disk, copies it with `asr` onto another, named `Darwin9`, from which the iMac then starts. [How testing is done](testing.md) follows both paths to a running system.

## Installing it

[scripts/install-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/install-image) does that copy for anyone, on any PowerPC Mac, from Leopard and as root. It asks where the image goes, then the time zone, the NTP server, the administrator account's name and password, the host name, a file of SSH public keys, whether SSH takes passwords, and whether to make PowerDarwin the startup disk, and only once it has every answer, and the word `yes`, does it change a disk:

| Choice | Option | What it does |
|---|---|---|
| A new partition | `--shrink=<volume> --size=<size>` | `diskutil resizeVolume` shrinks a Journaled HFS+ volume, which keeps its files, Leopard's own included, and makes a partition named `PowerDarwin` of that size, 10 GB if none is given, in the space freed at its end |
| An existing partition | `--partition=<partition>` | the partition is erased; one that holds no HFS+ volume is first formatted with `diskutil eraseVolume` |
| A whole disk | `--disk=<disk>` | `diskutil partitionDisk` erases the disk and gives it an Apple Partition Map with one partition |

It refuses an image without `sudo` or `pam_securityserver`, which the account needs, before it asks anything. Once it has every answer, and before it changes any disk, it runs `configure-image --check` with them, which checks the account's name and full name, the host name, the key file and the host keys, as the real run would. It refuses a disk without an Apple Partition Map, from which a PowerPC Mac cannot start, a partition of less than 2 GB, and the partition or disk of the running system, the image or the script. The new partition is found by its volume's UUID, not its number: Leopard's `diskutil` renumbers partitions when it adds one, and `eraseVolume` puts 128 MB of free space in front of the partition it formats, which renumbers it and every one after it. Open Firmware's `boot-device` names the startup disk by its partition number, so when the startup volume's number changes, the script makes it the startup disk again with `bless --mount <volume> --setOF`.

Then `asr`, Apple Software Restore, copies the image onto the partition. `asr` copies blocks only from an image it has scanned, so the script first converts `PowerDarwin.dmg` to a compressed copy beside it, `PowerDarwin-asr.dmg`, and scans that with `asr imagescan`; it does so again only when the image is newer. `asr restore --erase` writes the image's volume onto the partition and grows it to the partition's size. The script turns on owners for the volume with `vsdbutil -a`, and then writes these:

- `/etc/localtime`, a link to the zone chosen, which must be in the image's `/usr/share/zoneinfo`; Leopard's own zone is offered.
- `/etc/ntp.conf`, with the server chosen; Leopard's own is offered, or else `time.apple.com`.
Then it runs `configure-image` on the volume with the answers, the password on its standard input ([Setting it up](#setting-it-up)).

With `--startup-disk`, or a yes, it ends with `bless --mount <volume> --setOF`, which makes PowerDarwin the startup disk.

With `--without-x11`, it removes X11 from the volume right after the restore, before it writes the files above ([Without X11](#without-x11)).

## Setting it up

[scripts/configure-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/configure-image) sets up a volume before its first boot. `install-image` runs it on the volume it has just restored, and anyone can run it on a raw image, such as a release's `PowerDarwin-<name>.img`, before QEMU starts it: on a current Mac, on Leopard or on Linux, as root, with `--image=<file>`, or with `--volume=<folder>` for a volume already mounted with its owners. With `--image`, a Mac attaches the image with `hdiutil attach -owners on`; Linux finds the HFS+ partition in the image's Apple Partition Map and mounts it with the kernel's `hfsplus` driver, with `force`, which that driver needs to write a journaled volume. It writes without the journal, and leaves its own mark as the last system to mount the volume; at the next mount, xnu sees that mark, that of a system that does not journal, and empties the journal instead of replaying it over the new files (`hfs_late_journal_init` in `bsd/hfs/hfs_vfsutils.c`). Either way, the script unmounts the image at the end, and removes its mount point only once it is empty: an image that does not unmount stays mounted, and the script says where. It takes the account's name with `--user`, its password from the terminal, twice, or as one line from its standard input, every character kept. It refuses a volume that is already set up, that is, one with an account whose user ID is 500 or more, or one that has no `sudo` or `pam_securityserver`, or ignores owners. It checks everything, and makes every file in a folder of its own, before it writes anything to the volume, so that a key file without a key it can use, say, leaves the volume as it was. Then it writes:

- The account, in `/var/db/dslocal/nodes/Default/users/<name>.plist`: the user ID 501, the first that Leopard gives, the group `staff` (20), the home folder `/Users/<name>`, the shell `/bin/bash`, a new GUID from `uuidgen`, and `;ShadowHash;` with `********` for its password, as Leopard's own accounts have. The account is added to the group `admin`, by name and by GUID, and `sudo`'s `/etc/sudoers`, as Apple ships it, lets that group run any command as root. Root keeps its `*`.
- The account's shadow hash, `/var/db/shadow/hash/<GUID>`: DirectoryService keeps six hashes of a password in one file of 1,240 hexadecimal digits, and checks the first of them that is not all zeros, in an order that starts with the salted SHA-1. Its own operation for setting a hash directly, `kAuthWriteSecureHash`, writes the salted SHA-1 alone and zeros for the others, and so does the script: 4 bytes of salt from `openssl rand`, then the SHA-1 of the salt and the password, made with `openssl dgst -sha1`. Every character of the password counts; it takes up to 127. `passwd` itself would not do, as it needs the DirectoryService of the running system.
- With `--authorized-keys=<file>`, `~/.ssh/authorized_keys` in the home folder, with the RSA and DSA keys of the file. The image's sshd, OpenSSH 5.1, reads no other type, so the script leaves out the others and says how many.
- With `--host-name=<name>`, `HOSTNAME=<name>` in `/etc/hostconfig`, which configd reads first, before the names that DHCP, DNS or Bonjour give.
- The SSH host keys, `/etc/ssh_host_key`, `/etc/ssh_host_rsa_key` and `/etc/ssh_host_dsa_key`, for the types `rsa1`, `rsa` and `dsa`. With `--host-keys=<folder>`, it copies those the folder holds, such as the keys of an earlier install, so that clients still know the machine. Otherwise it runs the `ssh-keygen` of the machine it runs on with the arguments of Apple's `sshd-keygen-wrapper`, `-q -t <type> -f <file> -N "" -C ""`, and `-m PEM`, so that a current `ssh-keygen` writes a key in the form OpenSSH 5.1 reads. Leopard's makes all three; a current Mac's, or a current Linux's, makes only the RSA key. The two others are of no use to a current client: `rsa1` serves only version 1 of the SSH protocol, which Apple's `sshd_config` turns off with `Protocol 2`, and current OpenSSH no longer takes DSA keys.
- `/etc/sshd_config`, with `PasswordAuthentication no` and `ChallengeResponseAuthentication no` in place of Apple's commented-out defaults, unless `--password-login` is given. Both are needed: Apple's sshd uses PAM, which would otherwise take a password through keyboard-interactive login. When one of the three host keys is missing, it also turns on the `HostKey` lines of the keys it has, so that sshd reads only those.
- `ssh.plist`, with `Disabled` false, as turning on Remote Login does, when a key is given or `--password-login` allows a password: otherwise no one could log in over SSH, and SSH stays off. When one of the three host keys is missing, its `Program` is `/usr/sbin/sshd` in place of `/usr/libexec/sshd-keygen-wrapper`, so that launchd starts sshd itself.

Each file is written beside its place, as `<file>.configure-image`, readable only by its owner until its mode is set, then moved into it with `mv`, which replaces it in one step, so that a script stopped halfway leaves either the old file or the new one. The account's own records come last, so that a run stopped before them can be run again.

The host keys matter on the iMac. For each connection to port 22, launchd runs Apple's `sshd-keygen-wrapper`, from OpenSSH 95.1.5, before `sshd`: it makes each of the three keys whose file is missing, and `ssh-keygen` writes a key's file only once the key is made. Every connection made in those seconds therefore starts its own `ssh-keygen`: on the first boot of an installed image without keys, a test that tried port 22 to see when the iMac was up started 105 of them, which slowed one another on its one processor and raised the load average to 128, and sshd answered no client for about 7 minutes. With the three keys made by Leopard's `ssh-keygen`, the wrapper makes none. Where the script could make only the RSA key, the wrapper would make the two others in the same way, and the `ssh-keygen` of an emulated processor is slower still: so launchd starts sshd without the wrapper, and in QEMU the first login with a key takes a few seconds after boot.

## Without X11

X11 is on every image, and on every release ([X11](../system/x11.md)). Both scripts can leave it out, for a system that has no use for it: `make-test-image --without-x11` makes an image without it, and `install-image --without-x11` removes it from an image that has it, such as a release image. `build-image --without-x11` does not build X11 at all, and makes the image with `make-test-image --without-x11` ([darwinbuild and the build machine](darwinbuild.md#the-build-order)).

An image made with `--without-x11` holds nothing of X11:

- no Root of the six X11 projects that `manifest/x11-projects` lists, X11proto, X11misc, X11libs, X11server, X11apps and X11fonts: no `/usr/X11`, and none of the 27 files and links they install elsewhere, the links `/usr/X11R6` and `/usr/include/X11`, `/etc/paths.d/X11` and `/etc/manpaths.d/X11`, which add `/usr/X11/bin` and `/usr/X11/man` to the search paths, `pkg-config` in `/usr/local/bin`, three licences in `/usr/local/OpenSourceLicenses`, six files in `/usr/local/OpenSourceVersions`, xdm's launchd job in `/System/Library/LaunchDaemons`, and the six projects' receipts;
- none of the files the script writes for X11 ([The files it writes](#the-files-it-writes)): `/etc/sshd_config` stays as OpenSSH installs it, with `#X11Forwarding no`, and there is no `/etc/pam.d/xdm` and no font cache;
- no notices of the six projects in `/usr/share/doc/PowerDarwin/notices/`, since none of their code is on the image.

What other projects say of X11 stays too, as on Leopard without X11: man's `/etc/man.conf` names `/usr/X11/man` among the folders of manual pages, which `man` skips when it is missing, and OpenSSH's `/etc/sshd_config` and `/etc/ssh_config` hold X11's options commented out. developer_cmds stays. `startx` needs its `hexdump`, but it is one of Darwin's own projects, and Leopard has its `hexdump`, `od` and `ctags` with or without X11. Releases have X11, so the script refuses `--release` with `--without-x11`.

`install-image --without-x11` removes X11 from the volume once `asr` has restored the image. It reads what to remove from the receipts on the volume: darwinbuild puts into each Root a receipt, `/usr/local/darwinbuild/receipts/<project>`, that lists every file and link of the Root, and `make-test-image` copies it onto the image with the rest. For each of the six projects, the script removes each file and link that the receipt lists outside `/usr/X11`, then the receipt and the project's notices. Then it removes `/usr/X11` and `/etc/pam.d/xdm`, and turns `X11Forwarding yes` in `/etc/sshd_config` back into `#X11Forwarding no`, which gives OpenSSH's file back byte for byte. It removes a link without following it, and no folder but `/usr/X11`. It keeps, and says so, a path that another project's receipt on the volume lists too, and a path whose folder, once its links are followed, is not on the volume, so that a link with an absolute target never leads the removal onto the running system: on today's images no other Root installs a file at any of those paths, and each folder they are in comes from another Root, so nothing else goes. Before it removes anything, it reads the six receipts whole, and stops if one is missing, at a line that is not a file, a link or a folder with its path, or at a path with `..`. On an image without X11, it says so and removes nothing.

The two ways end in the same system. On the build machine, an image made with `--without-x11` and a full image made from the same Roots were compared file by file, with each file's owner, mode, link target and MD5. Once `install-image`'s removal had run on the full image, both held the same 35,596 files, links and folders, of which 29,638 files: `/etc/sshd_config` came back byte for byte as OpenSSH installs it, and the removal kept nothing. The only differences were the empty folder named after each volume's UUID in `/System/Library/Caches/com.apple.bootstamps`, and `.Trashes` and `.com.apple.timemachine.supported`, which Leopard writes on a volume it mounts for writing. Each image was then installed with `install-image` onto a disk image, the full one with `--without-x11`, and the two installed systems differed only in their SSH host keys and root's password hash, which every install makes anew. `check-image` passed on the image without X11, listing only the 24 files of the table, the two of the test password and the documents, and failed on a copy of the full image given a link into a build folder and one library less.

In QEMU, the image without X11 started, and root logged in over SSH. It held no `/usr/X11`, no file or link of the six projects, no launchd job or PAM file for X11, no program or library that links one in `/usr/X11`, and no link that points there; `path_helper` gave a `PATH` without `/usr/X11/bin`, `man` found its pages, and developer_cmds' `hexdump`, `od` and `ctags` were in `/usr/bin`. It used 713 MiB of its 1,600 MiB, against 852 MiB for the full image.

## Releases

### A release image

`make-test-image --release=<name>` makes the image that a release publishes. `<name>` is the release's name, which is also its tag on GitHub. Three things change from a test image: the script ignores `root-password.hash`, so root has no password; the time zone is UTC and the NTP server `time.apple.com`, Leopard's own default, instead of the build machine's, unless `--time-zone` or `--ntp-server` says otherwise; and the image's `NOTICE` names the release, whose page holds the source. Everything else, files and checks, is the same.

### The notices

[scripts/collect-notices](https://github.com/nyg/PowerDarwin/blob/master/scripts/collect-notices) `<source folder> <APSL 2.0 text> <output file>` reads one project's staged source, after its patches, and writes two things into the output file: every licence file of the source, `COPYING`, `LICENSE`, `COPYRIGHT`, `NOTICE`, FreeType's `FTL.TXT` and the like, but the APSL 2.0, which `licenses/` holds already, each text once with the path of every file that holds it, so that a project that bundles many packages, such as X11libs, names each package's licence; and every distinct comment, among the first 400 lines of its C, C++, Objective-C, assembler, yacc and lex files, that holds a copyright and licence terms, but those under the APSL or a GNU licence, whose texts are elsewhere. Those are the BSD, MIT, ISC and similar notices whose licences ask that a binary come with them. Each notice is written once, with the first three files it heads. `make-test-image` runs it once for the source of each project with a Root in the build folder, which for a project built from another's source, such as Libc_debug from Libc's, is the source that `darwinxref original` names, and for CarbonHeaders 18.1, into `/usr/share/doc/PowerDarwin/notices/<project>-<version>.txt`: more projects than the image holds, which costs a few files and keeps none out. Apple's builds of some projects, bash, OpenSSH, Perl, Python and others, also install the licences of the code they did not write into `/usr/local/OpenSourceLicenses`, as they do on Leopard. For zip, whose source holds Info-ZIP's Zip and UnZip only as the tarballs its build unpacks, Info-ZIP's licence is there alone, in `zip.txt` and `unzip.txt`: `collect-notices` does not open tarballs.

### What a release holds

| File | What it is |
|---|---|
| `PowerDarwin-<name>.img.gz` | the raw image, with an Apple Partition Map and one HFS+ volume, gzipped: QEMU starts it once unpacked, `install-image --image=` puts it onto a Mac's partition, and written whole onto a USB key, it starts an iMac G5 ([Booting](../system/booting.md)) |
| `PowerDarwin-<name>-source.tar` | the kit that built it, without its Roots: this repository at the release's commit, with its patches, replacements, build lists and scripts, every source tarball as it was fetched, each with its SHA-256 in `manifest/9L30.sha256`, and D49's generated parser in `inputs/` |
| `SHA256SUMS` | the SHA-256 of the two, in the form `shasum -a 256 -c` and `sha256sum -c` read |

One image serves QEMU and the Macs, so there is one file to download and to check. Each file is under 2 GiB, GitHub's limit for a file of a release: in a test release made from a build folder on the build machine, the image was 182 MB gzipped, 1,678 MB unpacked with 667 MB used, and the source 1,183 MB. The release is in `nyg/PowerDarwin`, as the image is this project's own work, and the source is in the same release as the image. `nyg/PowerDarwin-roots` keeps the inputs of a build: Apple's Roots, and the source tarballs that GitHub's copies of Apple's projects lack.

### make-release

[scripts/make-release](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-release) runs as root on the build machine, from the kit that built the image, after `make-test-image --release=<name>`. It refuses an image that:

- holds a file that `check-image` finds in no Root and that `make-test-image` does not write;
- has a `NOTICE` that does not name the release, or lacks its licence texts or notices;
- has a password for any account in `/etc/master.passwd` or the local directory, a shadow hash, Samba accounts, an account with a user ID of 500 or more, a folder in `/Users` but `Shared`, SSH host keys, or SSH logins by password turned off, or has SSH on, or starts sshd without `sshd-keygen-wrapper`, or runs another program than getty on the console, or lacks `sudo` or `/etc/sudoers`;
- holds a file that a boot or a build would leave: `.DS_Store`, `.fseventsd`, `.Spotlight-V100`, a shell history, a swap file, dyld's shared cache, BootCache's playlist, or a non-empty log or temporary file;
- holds, in any file, the build machine's user folder, the build folder's or the kit's path, the machine's host names, the MAC address or IPv4 address of any of its interfaces, or the hash of `root-password.hash`.

Then it writes the three files and `release-notes.md`, the start of the text of the release's page, into `/private/var/tmp/PowerDarwin-<name>`. It checks every source tarball of the kit against `manifest/9L30.sha256` first, as `build-image` does. The test release took it 8 minutes 30 seconds on the build machine, an iMac G5 (`PowerMac12,1`).

[scripts/publish-release](https://github.com/nyg/PowerDarwin/blob/master/scripts/publish-release) runs on the current computer, in a clone of the repository, on that folder copied there. It checks the files against `SHA256SUMS`; the source tar's repository files against the tree of the commit it is given, which must be on GitHub, file by file and mode by mode; and the source tar's tarballs against its own `manifest/9L30.sha256`. It refuses a name that is already a release or a tag. It writes the text of the release's page, `release-page.md`, into the folder: `release-notes.md`, then a changelog that [git-cliff](https://git-cliff.org) makes with [cliff.toml](https://github.com/nyg/PowerDarwin/blob/master/cliff.toml) from the commits since the previous release, the latest tag of the same Apple build at or before that commit, grouped by kind, each with its commit and pull request; the clone must hold the repository's release tags, and it stops when no commit follows the previous release. Then it prints the `gh release create` command that makes the release and its tag at that commit, with the three files and that text, and runs it only when given `--yes`. Nothing is uploaded by hand, and the release records the commit whose scripts made its image.

### What the build machine leaves

A test image takes the build machine's time zone and NTP server, and its test password's hash; a release image takes none of them. An audit of a release image, file by file, for the build machine's user folder, the build folder's and the kit's paths, its host names, the MAC and IPv4 addresses of its interfaces and the owner of each file found these, which `make-test-image` removes or changes:

- The volume's root folder, and the nine CarbonHeaders headers, which `hdiutil` and `make` give to the build machine's user (above).
- Leopard adds `/.Trashes` and an empty `/.com.apple.timemachine.supported` to a volume it mounts, and the script removes both before it detaches the image. `check-image` cannot see an empty file: its MD5 is that of every empty file of the Roots.
- The blocks of the files removed from the Roots, which stay in the raw image unless the free space is filled with zeros (above).

Four programs keep the names of the machine and the user that built them, as Apple's own keep those of Apple's build machine, and the image script cannot remove them without changing a built binary: Perl's configuration (`Config_heavy.pl` and `CORE/config.h`) records the host name and the user who ran `Configure`, as `cf_by`, `cf_email`, `perladmin`, `myhostname` and `myuname`; Vim records them as "Compiled by"; Samba's `smbd` and `vfstest` record the host's `uname` as "Built on"; and `lsof` records the host name and its `uname -a`, both of which `lsof -v` prints. Leopard's own Perl says `_www@b68.apple.com`. So `build-image` builds every project under neutral names, the host name `powerdarwin.invalid` and the login name `root`, and in UTC, through `run-darwinbuild` ([D125](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d125), [darwinbuild and the build machine](darwinbuild.md#what-a-build-records)). `make-release` refuses an image that holds the build machine's own host names, and takes `powerdarwin.invalid` as a name that may be published; a Root built without `run-darwinbuild` therefore stops a release, and `--public` declares any other name that may be published. The kernel's version string names `root`, the user that ran darwinbuild. Without D125, the builds date themselves in `US/Pacific`, the zone of the BuildRoot that system_cmds' Root sets, and not the build machine's.

### What the licences ask

This is the project's reading of the licences, not legal advice.

- The APSL 2.0, which covers most of Darwin, asks that whoever deploys Covered Code with changes make the source of those changes available, for as long as they deploy it or 12 months, whichever is longer (section 2.2(c)), and that a copy of the licence go with every copy of the source (2.1(b)). Whoever deploys it "in object code, executable form only" must also include "a prominent notice, in the code itself as well as in related documentation, stating that Source Code of the Covered Code is available" and where (2.3). The release holds the source and the patches, the source tarballs hold Apple's licence files, and the image's `NOTICE` says where the source is.
- The GNU General Public License, version 2, of bash, gcc, cctools' assembler, GNU make, grep, GNU sort in text_cmds, Samba and OpenFWWF ([D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130)), asks that a copy of the licence go with the program (section 1), and that the executable come with "the complete corresponding machine-readable source code" (3(a)): "all the source code for all modules it contains, plus any associated interface definition files, plus the scripts used to control compilation and installation of the executable", with no exception for what an operating system ships when "that component itself accompanies the executable", as it does on an image. Offering "equivalent access to copy the source code from the same place" counts as distributing it. The release's source tar is that source, with darwinbuild's source, the build lists and the scripts, in the same place as the image; the licence texts are in the sources and in the notices on the image. No source of the image's projects carries the GPL version 3.
- The BSD, MIT and ISC licences of the commands, libraries and drivers from BSD, of OpenSSL, OpenSSH, Kerberos, `sw_vers` ([D121](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d121)) and of this project's own replacements ask that a binary come with their copyright notices and terms, "in the documentation and/or other materials provided with the distribution". `/usr/share/doc/PowerDarwin/notices` holds them, beside the licence files of each source.
- The Apache License 2.0 of launchd and autozone asks for a copy of the licence (section 4(a)), which `licenses/` holds.

## Where to look

- [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image), [manifest/x11-projects](https://github.com/nyg/PowerDarwin/blob/master/manifest/x11-projects), [scripts/check-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-image), [scripts/install-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/install-image), [scripts/configure-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/configure-image), [scripts/collect-notices](https://github.com/nyg/PowerDarwin/blob/master/scripts/collect-notices), [scripts/make-release](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-release), [scripts/publish-release](https://github.com/nyg/PowerDarwin/blob/master/scripts/publish-release) and [cliff.toml](https://github.com/nyg/PowerDarwin/blob/master/cliff.toml).
- [LICENSES/APSL-2.0.txt](https://github.com/nyg/PowerDarwin/blob/master/LICENSES/APSL-2.0.txt), sections 2.1 to 2.3, and the GNU General Public License, version 2, in bash's `COPYING`, sections 1 and 3.
- Deviations: [D21](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d21), [D44](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d44), [D78](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d78), [D89](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d89), [D91](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d91), [D94](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d94), [D111](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d111), [D112](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d112), [D113](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d113), [D121](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d121), [D124](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d124), [D125](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d125), [D163](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d163), for an Intel build machine.
- [README.md](https://github.com/nyg/PowerDarwin/blob/master/README.md), "Install it", for `install-image`.
- In OpenSSH-95.1.5: `sshd-keygen-wrapper` and `launchd-ssh.plist`, for the host keys. In sudo-28: `sudo/sudoers` and `patches/patch-sudoers`, for the group `admin`. In configd-212.2: `Plugins/IPMonitor/set-hostname.c`, for `HOSTNAME` in `/etc/hostconfig`.
- [The boot chain](../background/boot-chain.md), for what Open Firmware and BootX do with the blessed folder and the driver cache.
