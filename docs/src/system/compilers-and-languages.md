# Compilers, Perl, Python and Ruby

## What you will learn

- What a C compiler needs on the machine where it runs, besides the compiler.
- How the release's own toolchain is built for PowerPC only, and how it was checked against Apple's builds of it before anything was built with it.
- What stands between Apple's Perl, Python and Ruby and a build from source: DTrace probes, Carbon, and settings that Apple's build list lacks.
- What the image holds for the compiler that no build makes: CarbonHeaders' headers and a `dsymutil` that does nothing.
- How the compiler and the languages are proved, in a chroot of the image and on an iMac G5 (`PowerMac12,1`).

## What works

The image compiles with the tools that build it. `cc`, `gcc-4.2`, `c++` and `g++-4.2` build C and C++ programs for PowerPC, 32-bit and, with `-arch ppc64`, 64-bit, against the headers, start-up code and libraries on the image; `ar`, `ranlib`, `nm`, `otool` and `make` work beside them, and a CoreFoundation program builds. Perl 5.8.8, Python 2.5.1 and Ruby 1.8.6 run with their usual modules, those that need Apple's closed frameworks aside. All of this was proved in a chroot of the image on the build machine and on the iMac; QEMU's `mac99` has not run it.

## What compiling needs

`cc hello.c` looks like one program and is several. `cc` is a driver: it runs `cc1`, the compiler proper, which turns C into assembly; `as`, the assembler, which turns that into an object file; and `ld`, the linker, which joins the object file with start-up code and libraries into a program. Each needs files of its own: the headers that `#include` names, such as `stdio.h`; `crt1.o`, the start-up code that calls `main`; and the libraries to link against, `libSystem` first ([libSystem, dyld and CoreFoundation](libsystem.md)).

Rule 4 says which tools: "Builds use `gcc` 5465, `gcc_42` 5531, `cctools` 667.3 and `ld64` 77.1." ([The rules](../method/rules.md#rule-4-the-releases-own-toolchain)). The image carries them, built from source, so that the system compiles with the same tools that build it.

A compiler on the image needs more than the compiler:

- C headers. Libc's are a project of their own, `Libc_headers`. `make-test-image` copies `/usr/include` alone from 16 header projects, from Libc_headers to objc4, whose libraries, where they have any, are already on the image ([Making the image](../method/making-the-image.md#the-headers)).
- `crt1.o`, from Csu.
- CarbonHeaders' headers, such as `AvailabilityMacros.h`, `TargetConditionals.h` and `MacTypes.h`, which many others include. Its 9L30 version has no source; the build environment uses the headers of Apple's 9G55 Root ([D10](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d10)), and the image gets those of CarbonHeaders 18.1 ([D111](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d111), below).
- `libSystemStubs.a`, which gcc links into every program ([D110](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d110), below).
- A `dsymutil`, which gcc runs after a one-step `-g` build ([D112](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d112), below).

## The toolchain

gcc 5465 builds `gcc-4.0`, `g++-4.0` and `cpp-4.0`, and gcc_42 5531 builds `gcc-4.2`, `g++-4.2` and `cpp-4.2`, each with its compilers proper. The compilers make PowerPC code, 32-bit and, with `-m64`, 64-bit, and are themselves `ppc7400` binaries. They make no Intel code ([D100](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d100), below).

cctools 667.3 gives the assembler and the binary tools, `as`, `ar`, `ranlib`, `libtool`, `lipo`, `nm`, `otool`, `strip` and the rest, 86 files; ld64 77.1 gives the linker, `ld`. gcc_select 66 makes the links that name the default compiler, `cc`, `gcc`, `c++`, `g++`, `cpp` and `gcov`, all to gcc 4.0, with `c89`, `c99` and `stdint.h`. gnumake 119 gives GNU Make 3.81.

## Perl, Python and Ruby

Apple's perl 51.1.4, python 30.1.3 and ruby 67.6 wrap Perl 5.8.8, Python 2.5.1 and Ruby 1.8.6 with Apple's changes. All three carry DTrace probes, markers in the code that a tracing tool can switch on; on the image they compile to nothing, since DTrace needs closed frameworks ([D97](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d97), [D103](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d103), below).

Python's Mac modules, the toolbox glue, link the closed Carbon and ApplicationServices frameworks, and its Build Applet and Python Launcher are Carbon applications. The image's Python has 62 extension modules: Apple's 99, less the 36 that need the glue, such as `MacOS`, `_Res` and `gestalt`, and `_tkinter`, since no Tk is built ([D71](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d71)). expat 6 and libffi 10 give it its XML parser and `ctypes`.

Every project is built for PowerPC only, `ppc64` kept where Leopard has it ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)), but for CFOpenDirectory and OpenDirectory ([D128](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d128)) and X11proto and X11libs ([D134](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d134)), built for `ppc` alone: `libruby` and the Python framework have `ppc` and `ppc64` slices, where Apple's also have `i386` and `x86_64`.

## How it is built

`make-test-image` puts on the image the Roots of Csu, SystemStubs, the toolchain, the languages and Samba, and the headers of the header projects. It leaves out `/Developer`, and Python's `wininst-*.exe`, Windows programs prebuilt in its source, by [rule 5](../method/rules.md#rule-5-open-source-only-in-the-image). The image is made at 1,600 MB, which fits the iMac's 2.1 GB `Darwin9` partition; built before [D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115), with Intel slices, the compilers and languages brought the files on it to 1.1 GB. [Making the image](../method/making-the-image.md) gives every step.

Two orders are forced by dependencies:

- Libc_headers 498.1.7, architecture 254.0.5 and Librpcsvc 15 are built before the compilers, each as a headers Root and as a Root, in 6 to 22 seconds each. gcc's build runs `fixincludes` over the build environment's `/usr/include` and installs repaired copies into gcc's own folder: built over Apple's downloaded headers, our gcc would carry copies of them onto the image.
- expat 6 and libffi 10 are built before python.

gcc took 59 minutes on the build machine, gcc_42 just over two hours and cctools 7 minutes. Perl took 22 minutes, Ruby 29 and Python 15.

Once a project is built, darwinbuild installs our Root of it into later build environments in place of Apple's ([darwinbuild and the build machine](../method/darwinbuild.md#ours-before-apples)). A compiler that miscompiled would therefore spread into everything built after it, so the toolchain was compared with Apple's before any build used it ([How it is proved](#how-it-is-proved)).

## What differs from Apple's

### Probes that compile to nothing (D97, D103)

`dtrace -h` turns a project's `.d` file into a header of probe macros, and ld64 loads `libdtrace.dylib` to link any object that holds a probe. libdtrace needs Apple's closed Foundation and Symbolication frameworks, even when built from dtrace's own source, so neither step can run in the build environment. Ruby, tried as a build tool, stops there:

```text
ld: couldn't dlopen() /usr/lib/libdtrace.dylib: … Library not loaded: …/Symbolication.framework/Versions/A/Symbolication
```

In Libc and DirectoryService the probes are patched out ([D12](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d12), [D75](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d75)). For perl and python, rule 2's first choice, the build environment, serves ([The rules](../method/rules.md#rule-2-the-smallest-fix-in-this-order)). [env/dtrace](https://github.com/nyg/PowerDarwin/blob/master/env/dtrace) goes into it as `/usr/sbin/dtrace` ([D97](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d97)) and does only what their builds ask, `dtrace -h -s <file.d> -o <file.h>`: for each probe of the file it writes a macro that does nothing and an `_ENABLED()` macro that is `(0)`. The probe sites compile to nothing, no object refers to a probe, and ld64 never loads libdtrace.

Ruby's tarball ships its `dtrace.h` already generated, and its build never runs `dtrace -h`, so for Ruby a patch replaces that header with the same kind of macros ([D103](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d103), [0001-dtrace-probes-without-libdtrace.patch](https://github.com/nyg/PowerDarwin/blob/master/patches/ruby-67.6/0001-dtrace-probes-without-libdtrace.patch)):

```c
#define RUBY_GC_BEGIN()
#define RUBY_GC_BEGIN_ENABLED() (0)
```

### Python without Carbon (D102, D99)

Carbon is closed, so the feature is left out. [D102](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d102), [0001-without-toolbox-glue-build-applet-and-python-launcher.patch](https://github.com/nyg/PowerDarwin/blob/master/patches/python-30.1.3/0001-without-toolbox-glue-build-applet-and-python-launcher.patch), configures python with `--disable-toolbox-glue`, so that `setup.py` skips the 36 modules of Apple's 99 that need the glue, and takes the two Carbon applications out of its install. Without the glue, an install step that reads Carbon resource files fails with `ImportError: No module named _Res`, so D102 removes that step too.

Apple's install then keeps unstripped copies of the modules, and that step fails:

```text
cp: directory /private/var/tmp/python/python-30.1.3.sym/lib-dynload does not exist
```

Apple's `ditto`, given several files and a folder, creates the folder. It is closed, and the shell-script stand-in that darwinbuild puts in its place does not; [env/ditto](https://github.com/nyg/PowerDarwin/blob/master/env/ditto) is darwinbuild's script with that change, and with its sources quoted, so that a source whose name holds a space stays one source ([D99](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d99)), changes to the build environment only.

### `libSystemStubs.a` on the image (D110)

gcc links every program with `-lSystemStubs`. In a chroot of the image without SystemStubs' Root, every C and C++ link fails:

```text
ld: library not found for -lSystemStubs
```

Built for the build list's `ppc i386`, the archive would not serve `cc -arch ppc64` either (`ld: warning in /usr/lib/libSystemStubs.a, missing required architecture ppc64`). So [D110](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d110) builds SystemStubs for `ppc` and `ppc64`, the PowerPC parts of Leopard's own archive, with the same 46 members in its ppc and ppc64 parts, and its Root goes on the image. Like D100, it changes a setting of the build list and no source. What SystemStubs holds is in [libSystem, dyld and CoreFoundation](libsystem.md).

### CarbonHeaders from Mac OS X 10.6 (D111)

CF's `CFBase.h` includes CarbonCore's `MacTypes.h` from a framework path ([D16](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d16)). Without it, CoreFoundation programs fail in a chroot of the image:

```text
CFBase.h:67:79: error: CoreServices/../Frameworks/CarbonCore.framework/Headers/MacTypes.h: No such file or directory
```

Leopard's copies of these headers come with the closed CoreServices framework and with Xcode, and CarbonHeaders' 9L30 version has no source. [D111](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d111) writes a replacement from Apple's own later source: `make-test-image` installs CarbonHeaders 18.1, of Mac OS X 10.6, the tarball that [D73](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d73) also uses in the build environment, with its own Makefile. That puts nine headers in `/usr/include`, and `MacTypes.h` again in a `CarbonCore.framework` inside an otherwise empty `CoreServices.framework`, where `CFBase.h` looks for it ([Making the image](../method/making-the-image.md#the-headers)).

### A `dsymutil` that does nothing (D112)

A compile and link in one step with `-g` makes gcc run `dsymutil` after linking (`gcc/config/darwin.h` in gcc-5465), as autoconf's `configure` scripts do with `-g -O2`. Apple's `dsymutil` is closed; the build environment has a wrapper for it ([D7](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d7)). On the image, `/usr/bin/dsymutil` is a script that exits 0 ([D112](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d112)), a replacement for the closed tool, as D7's wrapper is in the build environment. A one-step `-g` build then gets no `.dSYM` bundle, and a two-step build keeps its debugging information in its object files.

### The smaller ones

- [D100](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d100): Apple's build list builds every project for `ppc i386` unless it says otherwise, and for gcc that adds Intel cross compilers to the PowerPC ones. The project is for PowerPC only, so `manifest/plists/9A581.plist` sets `RC_ARCHS = ppc` for gcc and gcc_42, a choice rather than a fix.
- [D101](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d101): the build list gives python and ruby no dependencies at all, and perl none on vim, whose `ex` perl's install step runs. D101 adds them, from CF, OpenSSL and SQLite to zlib.
- [D98](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d98): Perl's build asks `sw_vers` for the system's version, to record a deployment target, and no Root in the build environment has `sw_vers`. [env/sw_vers](https://github.com/nyg/PowerDarwin/blob/master/env/sw_vers) prints Mac OS X 10.5.8, build `9L30`. The image has its own `sw_vers` ([Everyday commands](commands.md#sw_vers)).
- [D104](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d104): Ruby records its build flags in `rbconfig.rb`, which Apple's build then edits with a diff, `rbconfig.diff`, that expects Apple's flags exactly. D104 drops the build list's `-no-cpp-precomp`, which Apple's own build of ruby did not use.
- [D105](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d105): darwinxref puts the flags in another order, which moves the blanks between them, so D105 applies `rbconfig.diff` with `patch -l`, which lets any run of blanks match any other. Without D105 the build fails with `Hunk #2 FAILED at 74.`

## How it is proved

### The toolchain against Apple's

Before any build used it, our toolchain was compared with Apple's Roots of the same four projects, given the same input:

- bzip2 1.0.5's eight C files and ld64's `Options.cpp`, preprocessed once, compiled with each `cc1` and `cc1plus`, ours and Apple's, at `-O0`, `-Os` and `-O2`, to identical assembly: 54 files of 54;
- our `as` turned the 18 `-O2` files into objects identical to those of Apple's `as`;
- our `ld` linked bzip2 into a binary of 91,284 bytes, identical to the one Apple's `ld` made.

The check says nothing about running code: that bzip2, compiled by calling `cc1` without the driver's flags, hangs at start-up whichever toolchain made it. The tests below ran the code.

The Roots of Libc_headers, architecture and Librpcsvc hold 152, 90 and 30 files, the same as those of Apple's 9A581 Roots, apart from darwinbuild's receipts.

### The 25 checks

The same 25 checks ran in a chroot of the image on the build machine, where our programs run on our libraries ([How testing is done](../method/testing.md#a-chroot-on-the-build-machine)), and then on the iMac:

- the compiler: `cc`, `cc -O2`, `gcc-4.2`, `cc -arch ppc64`, `cc -g` in one step and in two, `c++` and `g++-4.2` with `std::map` and exceptions, a CoreFoundation program, a static library made with `ar` and `ranlib`, a dylib, `make`, `otool -L` and `nm`;
- perl with POSIX, Socket, Digest::MD5, Storable and threads;
- python with `_ssl`, `hashlib`, `bz2`, `_sqlite3`, `readline`, `_curses`, `plistlib`, `xml.dom.minidom` and `ctypes`, while `import MacOS` fails, which shows that the Carbon modules are really gone;
- ruby with socket, zlib, digest, openssl and readline, its `rbconfig` recording `-arch ppc -arch i386 -Os -pipe -fno-common` as Leopard's does, and `irb`;
- Samba's `testparm` ([Samba](samba.md)).

In the chroot all 25 passed, and `check-image` found every file of the image in the Roots of the builds but those that `make-test-image` writes ([Making the image](../method/making-the-image.md#checking-every-file)). The chroot found the gaps that D110 and D111 fill (above).

A chroot cannot show our kernel or the real partition. So the image was restored onto `Darwin9` on the iMac and made the startup disk from Leopard with `bless` ([Booting](booting.md)). sshd answered 76 seconds after the restart, and the 25 checks passed on the iMac itself. In another boot of the same partition, `gcc --version` reported Apple Inc. build 5465, `ld -v` ld64-77.1, perl 5.008008, Python 2.5.1, and ruby 1.8.6 patchlevel 287 `[universal-darwin9.0]`. Our `bless` then made Leopard the startup disk again. An image made after these boots passed the 25 checks in a chroot too.

The image of these tests predates [D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115): its compilers were PowerPC only, but its Perl, Python, Ruby, Samba and most libraries also carried `i386` slices, and some `x86_64`, as Apple's do.

## What is missing

- DTrace itself, and with it the languages' probes, which compile to nothing ([D97](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d97), [D103](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d103)).
- Python's 36 Carbon modules, Build Applet and Python Launcher ([D102](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d102)), and `_tkinter`, as no Tk is built.
- `.dSYM` bundles for one-step `-g` builds ([D112](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d112)).
- Intel code: the compilers make none ([D100](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d100)), and every project is built for PowerPC only ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)).
- A test in QEMU of the compiler and the languages, which were proved in a chroot and on the iMac only.

## Where to look

- DEVIATIONS.md: [D97](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d97) to [D105](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d105), [D110](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d110) to [D112](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d112) and [D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115); [D7](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d7), [D10](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d10), [D12](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d12), [D16](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d16), [D71](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d71), [D73](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d73) and [D75](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d75), which they build on.
- [env/dtrace](https://github.com/nyg/PowerDarwin/blob/master/env/dtrace), [env/sw_vers](https://github.com/nyg/PowerDarwin/blob/master/env/sw_vers) and [env/ditto](https://github.com/nyg/PowerDarwin/blob/master/env/ditto), which [scripts/prepare-buildroot](https://github.com/nyg/PowerDarwin/blob/master/scripts/prepare-buildroot) puts into the build environment.
- Patches: [python-30.1.3](https://github.com/nyg/PowerDarwin/blob/master/patches/python-30.1.3/), [ruby-67.6](https://github.com/nyg/PowerDarwin/blob/master/patches/ruby-67.6/).
- [manifest/plists/9A581.plist](https://github.com/nyg/PowerDarwin/blob/master/manifest/plists/9A581.plist): the entries of gcc, gcc_42, perl, python, ruby and SystemStubs.
- [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image): `header_projects`, CarbonHeaders, `dsymutil` and the image's size; [scripts/check-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-image).
- [README.md](https://github.com/nyg/PowerDarwin/blob/master/README.md): rule 4.
- In gcc-5465: `gcc/config/darwin.h`, the `dsymutil` run.
