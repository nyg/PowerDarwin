# libSystem, dyld and CoreFoundation

## What you will learn

- What libSystem, Darwin's C library, is made of, and which of its parts the rest of the book meets.
- What dyld, the dynamic linker, does, and how the image gets dyld's shared cache.
- How libSystem does without its three closed ingredients: DTrace's probes, the sandbox and quarantine.
- Where CF-Lite, the open part of CoreFoundation, falls short of Leopard's CoreFoundation, and how each gap is filled.
- What a static archive is, and why SystemStubs and libmd are built from source.

## What works

In QEMU's `mac99` and on an iMac G5 (`PowerMac12,1`), every program on the image runs on our libSystem and our dyld, and the programs that need CoreFoundation, launchctl and configd among them, run on our CF: CF-Lite 476.19, with code from Apple's later open releases where it falls short. Our libSystem exports what Leopard's does, but for two version strings. Its three closed ingredients are absent: it has no plockstat probes, its sandbox always refuses, and its quarantine functions do nothing. dyld's shared cache is built once, at an image's first boot, from a list that `make-test-image` writes.

## libSystem

On most Unix systems, the C library is one project: glibc or a BSD's libc. On Darwin, `/usr/lib/libSystem.B.dylib` is built from more than a dozen projects, each making a static library, which the Libsystem project links into one dynamic library. Every program on the system links it, directly or through another library, so nothing in the userland can be built and run before it.

```mermaid
block-beta
    columns 3
    top["libSystem.B.dylib, linked by Libsystem"]:3
    a["libc: Libc and Libsyscall"] b["libm: Libm"] c["libinfo: Libinfo"]
    d["libdyldapis: dyld"] e["liblaunch: launchd"] f["libnotify: Libnotify"]
    g["libdns_sd: mDNSResponder"] h["libmacho: cctools"] i["libcommonCrypto: CommonCrypto"]
    j["libkeymgr, libcopyfile"] k["libremovefile, libunc"] l["libsandbox, libquarantine: our stubs"]
```

The parts that matter most in this book:

- Libc: the C library proper, `printf`, `malloc`, threads. Libsyscall, part of xnu's source, adds the stubs that turn a call such as `read()` into a system call; Libsystem merges the two into one `libc`.
- Libinfo: user, group and host lookups such as `getpwnam`. On Leopard it asks DirectoryService, or reads `/etc` files when DirectoryService is not running ([Logins, accounts and passwords](accounts.md)).
- libdyldapis and liblaunch: the calls by which a program talks to dyld, such as `dlopen`, and to launchd.

### What a single-user shell links

A [single-user shell](../background/boot-chain.md#single-user) needs only a few programs. The kernel starts `/sbin/launchd` as process 1; launchd runs `launchctl`, launchd's command-line tool, which sees `-s`, prints the single-user banner and starts `/bin/sh`, a bash; the user then runs the disk tools, `fsck` to check the volume and `mount` to make it writable. Every one of them links libSystem:

```mermaid
flowchart TD
    sh["bash: /bin/sh"] --> libSystem
    sh --> shlibs["ncurses, libiconv, libgcc_s"]
    launchd --> libSystem
    launchctl --> libSystem
    launchctl --> libedit
    launchctl --> IOKit["IOKit.framework"]
    launchctl --> CF["CoreFoundation"]
    IOKit --> CF
    IOKit --> libz
    CF --> cflibs["libicucore, libobjc, libauto, libstdc++"]
    disk["fsck, fsck_hfs, mount"] --> libSystem
    libSystem --> dyld["dyld loads them all"]
```

launchctl is the odd one: it links IOKit and CoreFoundation, Apple's C library of strings, collections and property lists, which needs ICU, the Unicode library `libicucore`, and the Objective-C runtime.

## dyld and its shared cache

dyld is not part of libSystem. It is `/usr/lib/dyld`, the dynamic linker: the kernel maps it into every program that uses libraries, and dyld then finds and loads `libSystem.B.dylib` and every other library the program names.

Starting a program means loading its libraries and binding each call to its address, and many programs load the same libraries: `libSystem`, CoreFoundation, IOKit. dyld's shared cache does that work once: one file holds those libraries, already bound to each other, and dyld maps it into every process at the same address, through a region of memory the kernel shares between processes. Programs run without it, only more slowly.

The cache is built by `update_dyld_shared_cache`, from dyld 97.1. When a program starts and finds no cache for its processor, `libSystem` sends a message to the Mach service `com.apple.dyld`. launchd holds that name for dyld's job, `com.apple.dyld`, and starts the tool when the message comes. The tool reads lists of executables from `/var/db/dyld/shared_region_roots/` and puts the libraries they use in the cache.

On Leopard, that folder holds lists of executables from closed packages, such as Finder, Safari, Cocoa, QuickTime and Java, none of which the image has. Without the folder, the tool fails:

```text
/var/db/dyld/shared_region_roots/ does not exist
```

With no cache made, the next program to start asks again, and launchd starts the tool again, every few seconds, for as long as the machine runs. An empty folder is not enough: the tool then logs `no entries found in shared_region_roots` and makes no cache.

So `make-test-image` writes a list of its own, `Darwin.paths`, naming `/bin/sh` and `/bin/bash`, as Leopard's `Applications.paths` does, and `configd`, `DirectoryService` and `sshd`. dyld's job then builds the cache at the first boot, and launchd does not start it again.

## CoreFoundation and CF-Lite

CF, the CF-Lite project, is the open part of CoreFoundation, what Apple publishes as the CF project. Leopard's own CoreFoundation is larger and closed ([What Darwin is](../background/what-darwin-is.md)): it is built from more source than Apple published, and programs built against it use functions that CF-Lite lacks. Each gap met in this book is filled in one of four ways, or not at all:

```mermaid
flowchart LR
    cf["What our programs need from CoreFoundation"]
    cf --> lite["In CF-Lite 476.19"]
    cf --> back["Backported from Apple's later CF"]
    cf --> swift["From swift-corelibs-foundation"]
    cf --> stand["Stood in for"]
    cf --> closed["Missing: closed CoreFoundation only"]
    lite --> l1["strings, collections, property lists, bundles, run loops"]
    lite --> l2["CFUserNotification, its header now in CoreFoundation.h: D57"]
    back --> b1["CF-550: _CFBundleCreateIfMightBeBundle and two more: D54"]
    back --> b2["CF-635: binary property lists written to a stream: D62"]
    swift --> s1["CFStringTransform: D56"]
    stand --> f1["CFPreferencesAppValueIsForced, always false: D56"]
    closed --> c1["CFNotificationCenter: D21, D28, D50, D52, D109"]
    closed --> c2["CFFileDescriptor: D79"]
    stand --> f2["CFBridgingPriv.h, every object a CF object: D126"]
```

Rule 2 prefers Apple's own later code to a new patch ([The rules](../method/rules.md)), so two gaps are filled from Apple's later CF releases, CF-550 ([D54](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d54)) and CF-635 ([D62](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d62)), and one from Apple's swift-corelibs-foundation ([D56](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d56)). `CFNotificationCenter`, distributed notifications between processes, and `CFFileDescriptor` are in the closed CoreFoundation only, so anything that needs them is cut out or left unbuilt. Each such deviation is told with the project it changes: [D21](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d21) in [launchd, startup and the system log](startup.md#no-systemstarter-d21), [D28](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d28) in [Booting](booting.md#what-differs-from-apples), [D50](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d50) and [D52](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d52) in [Security and login sessions](security.md), [D109](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d109) in [Samba](samba.md#preferences-that-only-log-d109), and [D79](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d79) in [Logins, accounts and passwords](accounts.md#cffiledescriptor-replaced-by-a-thread-d79), which also tells [D126](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d126)'s [stand-in](accounts.md#a-stand-in-for-a-closed-header-d126) for a private header of the closed CoreFoundation.

## Static archives

A program uses a library in one of two ways. A dynamic library, such as `libSystem`, stays a file of its own: dyld loads it each time the program starts. Replace the file, and every program that uses it runs the new code at its next start.

A static library is an archive, a `.a` file that bundles object files. At link time the linker copies the members a program needs into the program itself, and the archive is not needed again. Its code then lives on inside every program linked with it, whatever happens to the archive later.

This matters for rule 5 ([The rules](../method/rules.md)), which keeps every Apple binary off the image. Replacing Apple's libraries in the build environment with ours changes what programs load. It does not change code that an archive has already copied into a program built earlier.

### SystemStubs

Every project in the build list names `SystemStubs` among its static libraries. Its archive, `libSystemStubs.a`, holds small functions for `ppc`, named like `printf$LDBLStub`. Leopard's `libSystem` has two versions of functions such as `printf` and `scanf` on PowerPC, one for an older 64-bit `long double` and one for the 128-bit type, named with `$LDBL128`. Each stub, with the helper `___stub_getrealaddr` in SystemStubs 6's `getrealaddr.c`, looks up the right version in `libSystem` when it is first called.

A stub only ends up in a program built to run on Mac OS X versions older than 10.4 as well, for which the system headers turn a call of `printf` into one of `printf$LDBLStub` instead of `printf$LDBL128`. So whether Apple's stubs reached the image can be checked, and they did, in OpenSSL ([How it is proved](#how-it-is-proved)). Our SystemStubs is built from source, and OpenSSL after it, so that OpenSSL's `___stub_getrealaddr` comes from our archive ([The build order](../method/darwinbuild.md#the-build-order)). gcc also links SystemStubs into every program it compiles, so the image holds the archive itself ([D110](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d110), [Compilers, Perl, Python and Ruby](compilers-and-languages.md)).

### libmd

ntp links `libmd`, a small library of message digests such as MD5, statically. libmd 2 is built from source for the same reason, before ntp, which is linked with our archive.

## How it is built

Libsystem 111.1.4 links its parts' static libraries into `libSystem.B.dylib`: its `Makefile` names the parts it links, and its `libsys/build-libc.pl` merges Libc and Libsyscall into one `libc`. It is built after all its parts ([The build order](../method/darwinbuild.md#the-build-order)), and our Roots of the parts it links but does not list are copied into the build environment first ([D14](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d14)). mDNSResponder gives it only `libdns_sd.a` ([D11](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d11)).

dyld 97.1 makes `/usr/lib/dyld` and `update_dyld_shared_cache`. For launchctl, the build adds IOKitUser, which makes IOKit.framework, and CF 476.19, ICU, objc4, autozone, libstdcxx and zlib. CF comes before IOKitUser, launchd and kext_tools, which need its `CFBase.h`, the one that includes CarbonCore's `MacTypes.h` ([D16](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d16)). SystemStubs 6 and libmd 2 are static archives; SystemStubs built from source in 25 seconds, libmd in 5.

Built as Apple's build list says, libSystem and dyld are fat binaries with four slices, one per processor: `ppc7400` (the G4 and later PowerPC processors), `ppc64`, `i386` and `x86_64`. This project builds for PowerPC only ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)), so ours keep `ppc7400` and `ppc64` ([The slices of a fat binary](../background/powerpc-macs.md#the-slices-of-a-fat-binary)), and CF, SystemStubs and libmd are built for `ppc` and `ppc64` ([Fat binaries](../method/darwinbuild.md#fat-binaries)).

## What differs from Apple's

### DTrace's lock probes left out (D12)

The first closed ingredient is DTrace, the tracing framework. Libc declares 18 probes for `plockstat`, a tool that measures lock contention in threaded programs. To use them, Libc's build runs `dtrace -h` to turn the probe definitions into a header, and the linker loads `libdtrace.dylib` to record the probe sites. DTrace's source is published, as the project dtrace 48.1, but both lean on the closed Foundation and Symbolication frameworks, which the build environment does not have:

```text
dyld: Library not loaded: …/Foundation.framework/Versions/C/Foundation
ld: couldn't dlopen() /usr/lib/libdtrace.dylib: … Library not loaded: …/Symbolication.framework/Versions/A/Symbolication
```

The first comes from `dtrace` in Libc's build, the second from Libsystem's final link. The missing parts are closed, so, as rule 2 asks, [D12](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d12) turns the feature off with a one-line [patch](https://github.com/nyg/PowerDarwin/blob/master/patches/Libc-498.1.7/0001-no-plockstat.patch) to Libc's `Platforms/MacOSX/Makefile.inc`, as Libc's own iPhone platform file already does; the pthread code then uses its built-in empty probe macros. Those 18 probes are the only DTrace probes in libSystem's parts, and nothing else in libSystem changes.

### A sandbox that always refuses (D13)

The second is the sandbox library. Libsystem links `-lsandbox`, Leopard's closed library behind `sandbox_init`, by which a program asks the kernel to restrict itself. Nothing in the build environment provides `libsandbox.a`, so [D13](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d13) adds a new one, in [replacements/sandbox/](https://github.com/nyg/PowerDarwin/blob/master/replacements/sandbox/), with the same seven exported symbols. Its `sandbox_init` always fails, with `ENOTSUP` and the message `sandbox is not available in this Darwin build`: a program that asks for a sandbox learns that it has none, instead of believing it is restricted.

### Quarantine that does nothing (D8, D15)

The third is quarantine, the closed library that marks downloaded files. [env/quarantine.h](https://github.com/nyg/PowerDarwin/blob/master/env/quarantine.h) gives copyfile do-nothing stubs ([D8](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d8)). But darwinbuild installs our libSystem into the build environment, where Apple's own tools run on it, and they call the library's 35 functions. Without them in our libSystem, ncurses' install fails in Apple's `tar`:

```text
dyld: Symbol not found: __qtn_file_alloc  Referenced from: /usr/bin/tar  Expected in: /usr/lib/libSystem.B.dylib
```

[D15](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d15) adds [replacements/quarantine/](https://github.com/nyg/PowerDarwin/blob/master/replacements/quarantine/), a stub with the same symbols, in which every call fails as if no file were quarantined. With both stubs, and with [D65](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d65) for the 64-bit slice, our libSystem exports what Apple's does, but for two version strings ([How it is proved](#how-it-is-proved)).

### `CFStringTransform` from Apple's later open CF (D56)

Without D56, SystemConfiguration fails to link:

```text
Undefined symbols: "_CFPreferencesAppValueIsForced", "_CFStringTransform"
```

`CFStringTransform` runs ICU's transliterator on a string: it can turn Greek into Latin letters, strip accents, or apply any chain of ICU transforms. SystemConfiguration uses it in `_SC_dos_copy_string`, which turns a name into plain ASCII for an old DOS code page, with this chain, in `SCDPrivate.c` of configd 212.2:

```c
transform = CFStringCreateWithFormat(NULL, NULL,
				     CFSTR("[^%@]; Publishing-Any; Any-Latin; NFKD; [:^ASCII:] Remove"),
				     set);
```

CF-476.19 does not have it. Apple's swift-corelibs-foundation, the open Foundation for Swift, includes a CoreFoundation, under the Apache 2.0 licence with a runtime library exception, and its `CFStringTransform.c` is Apple's own implementation. [D56](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d56)'s [patch](https://github.com/nyg/PowerDarwin/blob/master/patches/CF-476.19/0003-string-transform-and-forced-preferences.patch) adds that file to CF-476.19 with its licence notice, with the function and its 16 `kCFStringTransform…` constants. It changes only what 476 lacks: it includes CF-476's headers and ICU's `<unicode/utrans.h>`, uses CF-476's spin lock, and reads characters with `CFStringGetCharacters`, since 476 has no `CFStringGetCharactersFromInlineBuffer`.

`CFPreferencesAppValueIsForced` is different. It reports whether a preference was imposed by an administrator through managed preferences, a closed part of Mac OS X that the image does not have. So the patch declares it as Apple's header does and makes it return false: no value is forced, which is true on the image.

### Binary property lists written to a stream (D62)

Without D62, configd starts, loads its seven plug-ins, then logs:

```text
_SCSerialize() failed
SCDynamicStoreSetNotificationKeys() failed: Failed!
```

and launchd restarts it every 10 seconds. `_SCSerialize` is how configd turns a property list into bytes to send to a client. In `SCDPrivate.c`:

```c
stream = CFWriteStreamCreateWithAllocatedBuffers(NULL, NULL);
CFWriteStreamOpen(stream);
CFPropertyListWriteToStream(obj, stream, kCFPropertyListBinaryFormat_v1_0, NULL);
CFWriteStreamClose(stream);
myXml = CFWriteStreamCopyProperty(stream, kCFStreamPropertyDataWritten);
```

It writes the property list, in Apple's binary format, to a stream into memory, then takes back the bytes written. CF-476.19's binary writer, in `CFBinaryPList.c`, writes to a memory buffer or to a stream; its stream branch is one line:

```c
CFAssert(false, __kCFLogAssertion, "Streams are not supported on this platform");
```

A release build compiles assertions out. So the call does nothing, reports the bytes as written, and returns; the stream stays empty, `CFWriteStreamCopyProperty` finds no data, and every serialisation fails. Apple's 10.5.8 binary has the branch: its CoreFoundation is not CF-Lite. CF-635 published it. [D62](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d62)'s [patch](https://github.com/nyg/PowerDarwin/blob/master/patches/CF-476.19/0005-backport-binary-plist-stream-writing.patch) backports it, a loop of `CFWriteStreamWrite` calls that records an error if the stream is full or fails, with CF-476's error strings.

### The smaller ones

- [D11](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d11): mDNSResponder is built with the target that makes only `libdns_sd.a` for libSystem; its daemon, which does not compile for the `ppc64` that the library needs ([D65](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d65)), is not built.
- [D14](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d14): our Roots of the parts Libsystem links but does not list are copied into the build environment before it is built.
- [D16](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d16): CF's `CFBase.h` includes `MacTypes.h`, as the header of Apple's closed CoreFoundation does, so that `OSType` and `kNilOptions` exist ([patch](https://github.com/nyg/PowerDarwin/blob/master/patches/CF-476.19/0001-include-mactypes-like-apple.patch)).
- [D17](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d17): libgcc builds its own gcc 4.2.0 and compiles `crt2.o` with it; the patch gives that compiler the deployment target Apple's `gcc` sets by default.
- [D54](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d54): CF gains, from CF-550, the three symbols libsecurity_codesigning needs, `_kCFBundleResourceSpecificationKey`, `_CFBundleCreateIfMightBeBundle` and `_CFBundleCreateWithExecutableURLIfMightBeBundle`, which Apple's 10.5.8 CoreFoundation exports and CF-476.19's source lacks; they are adapted to 476, without CF-550's check for bundles built for the iPhone.
- [D57](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d57): CF's `CoreFoundation.h` includes `CFUserNotification.h`, as Apple's does, for diskarbitrationd.

## How it is proved

Every boot of the image, in QEMU and on the iMac, runs on our libSystem, dyld and CF, since the image holds only what the project builds or its scripts write ([Making the image](../method/making-the-image.md)).

Compared with Leopard's, our libSystem exports the same symbols, but for two version strings ([Binaries compared with Leopard's](../reference/binaries.md)). A build without the quarantine stub exported, on `ppc7400`, the same 4,084 symbols as Leopard's, but for the quarantine functions, which [D15](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d15) adds, and one version string. That comparison was made on a build for all four of Apple's architectures, before [D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115) left out the Intel ones.

The project scanned the 399 executables and libraries of an image with the everyday commands for the functions that `libSystemStubs.a` defines (`___stub_getrealaddr` and the `$LDBLStub` functions). It found one: `___stub_getrealaddr`, in the `ppc` slices of OpenSSL's `libcrypto.0.9.7.dylib` and `libssl.0.9.7.dylib`. So Apple's code had reached the image, in two files. Our archive, built from source, has 46 `ppc` members with the same code and data as those of Apple's archive, so the copy inside OpenSSL was exactly what our build makes. OpenSSL, built in 46 minutes 7 seconds with our SystemStubs in the build environment, takes its `___stub_getrealaddr` from our archive. When ntp was linked with our libmd, no other binary on the image held libmd's code.

With D56, SystemConfiguration linked, and exports what Apple's does. In a multi-user boot test in QEMU that added configd and its plug-ins, configd failed as above with a CF built without D62; with D62, it stayed up after `updateConfiguration(): no preferences.`

With `Darwin.paths` in place, at the next boot dyld's job built a 14 MB cache once (`regenerated cache for arch=ppc`), and launchd did not start it again; the image built its cache once in QEMU and on the iMac alike ([Everyday commands](commands.md#grep-ps-less-vi-syslogd-and-ntpd)).

In the system log of a boot on the iMac, the sandbox stub's only trace is `update`'s failed `sandbox_init` ([launchd, startup and the system log](startup.md#what-is-left-in-the-system-log)).

## What is missing

- libSystem has no plockstat probes, no working sandbox and no quarantine.
- Anything that needs `CFNotificationCenter`, distributed notifications between processes, is cut out or left unbuilt, wherever it appears; CF-Lite has no `CFFileDescriptor` either.
- `CFPreferencesAppValueIsForced` always says no, so managed preferences, closed anyway, have no effect.

## Where to look

- DEVIATIONS.md: [D8](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d8), [D11](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d11) to [D17](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d17), [D54](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d54), [D56](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d56), [D57](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d57), [D62](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d62) and [D65](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d65); [D110](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d110) and [D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115) for the architectures.
- [env/quarantine.h](https://github.com/nyg/PowerDarwin/blob/master/env/quarantine.h), [replacements/sandbox/](https://github.com/nyg/PowerDarwin/blob/master/replacements/sandbox/), [replacements/quarantine/](https://github.com/nyg/PowerDarwin/blob/master/replacements/quarantine/).
- [patches/Libc-498.1.7/](https://github.com/nyg/PowerDarwin/blob/master/patches/Libc-498.1.7/), [patches/CF-476.19/](https://github.com/nyg/PowerDarwin/blob/master/patches/CF-476.19/).
- [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image): `Darwin.paths`.
- [manifest/9L30.tsv](https://github.com/nyg/PowerDarwin/blob/master/manifest/9L30.tsv), for the projects' versions.
- [RESOURCES.md](https://github.com/nyg/PowerDarwin/blob/master/RESOURCES.md), for swift-corelibs-foundation.
- In Libsystem-111.1.4: `Makefile` (the parts it links) and `libsys/build-libc.pl` (Libc and Libsyscall merged).
- In dyld-97.1: `launch-cache/update_dyld_shared_cache.cpp` (the roots folder and its messages), `launch-cache/com.apple.dyld.plist` (the job and its Mach service), `src/dyldAPIsInLibSystem.cpp` (the message to `com.apple.dyld`).
- In configd-212.2: `SystemConfiguration.fproj/SCDPrivate.c` (`_SCSerialize`, `_SC_dos_copy_string`). In CF-476.19: `CFBinaryPList.c`.
- In SystemStubs-6: `getrealaddr.c` and the `s_*.s` stubs.
