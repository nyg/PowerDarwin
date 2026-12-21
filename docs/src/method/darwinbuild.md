# darwinbuild and the build machine

## What you will learn

- What darwinbuild does to build one project: from the build list, through a BuildRoot filled with the Roots the project depends on, to a new Root of its own.
- How darwinxref's database knows each project's version, dependencies and build settings, and how the options `-headers` and `-target` and another version change a build.
- Why the build machine is a PowerPC Mac running Leopard and Xcode 3.1.4, how an Intel Mac with Rosetta can be one too, and what darwinbuild does to its copy of Xcode.
- What a build records of the machine that runs it, and how `run-darwinbuild` keeps the machine's names and time zone out of the binaries.
- How the project's scripts stage sources and Roots on the build machine, and how `prepare-buildroot` turns every change to the build environment into a step that can be checked and repeated.
- How `build-image` runs every build in the order of `manifest/build-order`, why that order is as it is, and how `build-image --rest` builds 89 more projects of Apple's list, which are on no image.

## Three machines

The work uses three machines, the last two of which can be the same Mac: a current Mac, a build machine and a test Mac. The current Mac holds the repository, downloads the sources and Roots ([the previous chapter](sources-and-roots.md)), and runs QEMU. The build machine is a PowerPC Mac running Leopard 10.5.8 with Xcode 3.1.4 and darwinbuild, which builds every project in a build folder, `~/9L30`, and makes the test image in `/private/var/tmp`. The scripts that link the two run on the current Mac and reach the build machine over SSH; each takes the build machine's SSH host name as its first argument. So the current Mac needs an SSH login on the build machine, and, since `prepare-buildroot` runs `sudo` there over SSH without a terminal, `sudo` on the build machine must not ask for a password.

The image is tested in QEMU on the current Mac, and on a real PowerPC Mac, the test Mac, which keeps Leopard on one partition of its disk and starts the image from another. The build machine and the test Mac can be the same Mac, as they are here: the project's is an iMac G5 (`PowerMac12,1`), the reference machine on which the image is proved ([How testing is done](testing.md)). Any PowerPC Mac with Leopard 10.5.8 and Xcode 3.1.4 can be the build machine, and so can an Intel Mac with Leopard 10.5.8, Xcode 3.1.4 and Rosetta ([On an Intel Mac](#on-an-intel-mac)).

```mermaid
flowchart LR
    subgraph mac [current Mac]
        F["fetch-sources<br/>fetch-roots"]
        Q["boot-qemu<br/>QEMU mac99"]
    end
    subgraph bm [build machine, Leopard]
        D[darwinbuild]
        M[make-test-image]
    end
    I["test Mac<br/>Darwin9 partition"]
    F -->|"stage-sources<br/>stage-roots<br/>prepare-buildroot"| D
    D -->|Roots| M
    M -->|"image, copied back"| Q
    M -->|"image, restored<br/>with asr"| I
```

### Why a PowerPC Mac with Leopard

darwinbuild runs only on Mac OS X. Many projects are Xcode projects, built with `xcodebuild`, which is closed, and darwinbuild takes it from the Xcode installed on the host.

The build environment shares the host's kernel and daemons. The notes at the top of darwinbuild's `darwinbuild.in` warn that "items in the changed root still need to be compatible with the system daemons that are running". The host must therefore run the release being built: Leopard.

The programs a build makes run on the build machine as soon as they are installed into the build environment, since later builds use them: our `/bin/sh` runs the build scripts of the projects built after bash, and Apple's `tar` runs on our libSystem. So the build machine must run PowerPC binaries: natively on a PowerPC Mac, or through Rosetta on an Intel Mac.

Rule 4 asks for the release's own toolchain: `gcc` 5465, `gcc_42` 5531, `cctools` 667.3 and `ld64` 77.1, the compilers, assembler and linkers of 10.5.8. They are projects of the build list like any other, and darwinbuild installs them into each build environment from their Roots: Apple's for the builds that come before ours in the order, and ours after, which give the same output as Apple's for the same input ([Compilers, Perl, Python and Ruby](../system/compilers-and-languages.md#the-toolchain-against-apples)). Xcode 3.1.4 is the last Xcode for Leopard, not the one Apple built 9L30 with. One difference shows in IOKitUser: Xcode 3.1.4 writes MIG's output in one folder per architecture, and [D23](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d23) backports from IOKitUser 502 the script steps that look for it there. The build uses only its `xcodebuild` and closed helpers, which darwinbuild points at the toolchain's own compilers (below).

The build machine does not download. Leopard's TLS is too old for GitHub and archive.org, so the current Mac fetches and checks everything, and copies it across. To build PowerDarwin rather than work on it, no SSH is needed: [scripts/download-kit](https://github.com/nyg/PowerDarwin/blob/master/scripts/download-kit), on any current computer, packs the repo, the sources, the Roots and D49's parser into one file, the kit, and on the build machine [scripts/build-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/build-image) stages them and runs every build there ([The build order](#the-build-order)).

### On an Intel Mac

An Intel Mac running Leopard 10.5.8 with Xcode 3.1.4 can be the build machine too, and so can a Leopard guest under KVM on an Intel PC. Its Rosetta, Leopard's translator for PowerPC programs, runs the PowerPC binaries: the kernel hands each one to `/usr/libexec/oah/translate`, which translates it as it runs. Three changes make the build environment work there ([D163](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d163), [D164](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d164)), each of which does nothing on a PowerPC Mac:

- The build environment passes for a PowerPC Mac. Its `uname`, `machine` and `arch` print what a PowerPC Mac prints, the kernel version of `uname -v` included, so the `configure` scripts and makefiles that ask which processor the host has get the same answer as on the iMac.
- Rosetta runs inside it. The `D163` step of `prepare-buildroot` copies Rosetta into the build environment, since the kernel looks up the path of its PowerPC handler, `/usr/libexec/oah/translate`, inside the root of the process that starts a PowerPC program, and the build environment is a root of its own; that copy of `translate`, an Intel program, then runs with the build environment's libraries.
- The libraries that its Intel programs load keep an Intel slice. darwinbuild installs our Roots into the build environment as the builds go, so once our libSystem replaces Apple's, Apple's tools there would run under Rosetta, where a PowerPC `cc1` takes 9 times as long per file as its Intel slice. So on an Intel Mac, [env/intel/plist](https://github.com/nyg/PowerDarwin/blob/master/env/intel/plist) adds `i386` to the entries of the plist that darwinbuild loads ([Fat binaries](#fat-binaries)) for the 24 projects whose files those tools load or link: libSystem's, with its crt files and dyld, and libstdcxx, libiconv, libutil and zlib. gcc, gcc_42 and libgcc get an Intel-hosted slice of the same PowerPC compilers and the `libgcc_s` that `translate` loads, and the drivers `gcc-4.0` and `gcc-4.2` lose their Intel slice, so that a `cc` without `-arch` still compiles for PowerPC. bash, with the ncurses it links, and gnumake keep an Intel slice too, so that the build's shell and `make` run natively (below), and procmail, whose `configure` runs a test program again and again with ever more arguments, which Rosetta cannot run. Every other project builds for PowerPC alone, as on the iMac, so a `configure` script that learns a fact about the host by running a test program runs its PowerPC code, under Rosetta, and learns its byte order and sizes. On the G5 a test program built for `ppc` and `ppc64` runs as `ppc64`, which Rosetta cannot run; ncurses learns so whether `long` is wider than 32 bits, and on an Intel Mac the plist gives its `configure` the G5's answer. The same goes for gcc's and gcc_42's test of whether `as` takes the POWER4 form of `mfcr`: a G5's `as` assembles for the G5 by default, Rosetta's for an older PowerPC. perl's `Configure` asks all its questions so, and a G5's answers describe a 64-bit perl; on an Intel Mac a `config.over`, which `Configure` loads last, gives perl the 25 answers that differ ([D171](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d171)). ruby's `configure` gets the G5's answer to whether `getgroups` fills an array of `gid_t`, since under Rosetta `getgroups` writes past the last group it returns. The image keeps only the PowerPC slices, and none of the Intel machine headers that xnu and libstdcxx install for the build environment's Intel slices ([Making the image](making-the-image.md#on-an-intel-build-machine)).

The Intel slices bring faults of their own, each fixed where it shows: libgcc's Intel pass adds a 64-bit Intel library that our libSystem cannot link ([D167](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d167)); gcc_42 builds no compiler to make its Intel-hosted one with ([D168](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d168)); and Libm's Intel build installs a stray source file, `/usr/share/man/man3/log.s`, which `make-test-image` removes. A build machine with more than one processor brings one more: gcc_42 runs `make -j` with one job per processor, installs included, and libgomp installs `omp.h` once per multilib to the same path, so either the `ppc` or the `ppc64` header could come last. Its installs run one job at a time ([D169](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d169)), and the `ppc` header comes last, as on the iMac.

Rosetta deadlocks now and then when it delivers `SIGCHLD`, the signal of a child's exit, to a translated program. The program spins in the kernel call with which a thread waits for a spin lock, `thread_switch`, makes no other call, leaves its child a zombie, and ignores `SIGTERM`; only `kill -9` ends it. A PowerPC test program that only forks children and reaps them in its `SIGCHLD` handler hangs so after a few hundred forks, where its Intel build forks 4,000 in 5 seconds. With bash built for PowerPC alone, the build's `/bin/sh` hung so in one project in ten, and LDAPFramework's `configure` and `libtool` four times in a row, which is why bash and gnumake keep their Intel slice. For the PowerPC programs that remain, `build-image` watches each build for a translated program under it that has kept the processor busy at three checks a minute apart with the same zombie child, kills it, and builds the project again from the start, up to three times, so that no Root holds the output of a build cut short. The test program has also been seen to stop asleep beside its zombie child, using no processor; `build-image` leaves that form alone, since a program that waits for one child while another has already exited looks the same; a step it holds waits until `build-image` is stopped and run again, as after a crash of securityd (below).

Rosetta also does not pass an ignored signal on to a translated child. ksh's libast checks that a program it starts with `vfork` or `posix_spawn` still ignores `SIGHUP`; under Rosetta both checks fail, and ksh would start its commands with `fork` where a G5's ksh uses `posix_spawn`. The two tests skip that check when `sysctl.proc_native` says they run translated ([D170](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d170)), and are unchanged on a PowerPC Mac.

In a Leopard guest under KVM, the guest's securityd crashes now and then during the build, with a bus error, far more often while most of the build's programs run translated; whether a translated client sets it off is not known. launchd does not start it again, and any program that calls it afterwards waits for ever, so a step stops: its log stops growing, its programs use no processor, `ps -axco command | grep -x securityd` prints nothing, and new SSH logins fail with `SessionCreate() failed: 226`. To go on, start securityd again from a shell that is already open, with `sudo launchctl unload /System/Library/LaunchDaemons/com.apple.securityd.plist` and then `load` of the same file; stop `build-image` and every process under it, `run-darwinbuild` and darwinbuild included, since a program already waiting stays so; and run `build-image` again, which builds that step again from its start.

An Intel build of this order was compared with 9L30-2, the iMac's release image. Both hold the same 44,135 files, but for the darwinbuild receipts named by their content, and 36,704 are the same byte for byte. Of the others, all but a few differ only in build dates and times: in gzip headers, in Python's compiled modules, in manual pages, in fontconfig's caches and in the receipts. Kerberos' headers name other temporary files, BootX has another UUID, and libstdcxx's precompiled headers differ, since the build environment's compiler writes them, its Intel slice on an Intel Mac. The PowerPC code keeps the imports, exports and section sizes of the iMac's, with three exceptions: in Security, `cc1plus` instantiates `__uninitialized_copy_a` for another vector type, which leaves its exception table 4 bytes larger and its link-edit data 32 and 20 bytes smaller in its two slices; one function of libisc's `file.o` is one instruction shorter; and libstdc++'s static archives name their anonymous namespaces with a random number, which differs from one build to the next on any machine. Nor is the code the same byte for byte: an Intel-hosted `cc1` picks other registers in a few functions, and puts some functions in another order. 9L30-2's Python extension modules also hold an Intel slice; an image of this order holds none. A Leopard guest under KVM on a quad-core Intel laptop built the 356 steps of the order from an empty build folder in 378 minutes of builds; its securityd crashed seven times and left a step waiting, which was stopped and built again. `make-test-image` then made the image in 6 minutes. In QEMU the image boots and passes the same checks as 9L30-2.

## What darwinbuild does

darwinbuild is a set of shell scripts and a small database tool, written by Apple and kept on GitHub as [macosforge/darwinbuild](https://github.com/macosforge/darwinbuild), now archived. The project uses its `Darwin9` branch at commit `4848b7f`, unchanged. It builds one project at a time, as root: `sudo /usr/local/bin/darwinbuild <project>`, with the full path because Leopard's `sudo` leaves `/usr/local/bin` out of its search path. Every build is run in `~/9L30`, since darwinbuild takes its working directory as the build folder.

### The build folder

`darwinbuild -init 9L30`, run once in `~/9L30`, which then holds only `.build/` and the nine build lists copied into it, makes the build folder:

| Path | Holds |
|---|---|
| `.build/` | the build lists and darwinxref's database, `xref.db` |
| `Sources/` | the sources, as tarballs or unpacked folders |
| `Roots/` | the Roots darwinbuild makes, and `Roots/.DownloadCache/`, the downloaded ones |
| `Headers/` | the headers Roots darwinbuild makes |
| `Symbols/` | each build's unstripped binaries |
| `Logs/` | one log per build |
| `BuildRoot` | a link to the mounted build environment |

The build environment, the BuildRoot, is a sparse disk image, `.build/buildroot.sparsebundle`: an HFSX volume, the variant of HFS+ that tells upper-case from lower-case names, that may grow to 1 TB but takes only the room its files use. darwinbuild mounts it as `/Volumes/BuildRoot_9L30_` followed by the date and time it was made.

`-init` then loads the build list `9L30` into the database, reads its `inherits`, loads `9J61`, and so on down to `9A581`. It would download each list from `svn.macosforge.org` if the file were not already in `.build/`; since that host is gone, the lists are copied there first ([D2](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d2)), and darwinbuild finds them.

### darwinxref

darwinxref is darwinbuild's database tool, a C program over an SQLite file. Once the build lists are loaded, it answers every question darwinbuild asks about a project: `darwinxref version xnu` prints `xnu-1228.15.4`, `darwinxref dependencies -build xnu` the projects xnu needs to build, `darwinxref environment xnu` the settings to build it with. It also records which files each Root installed. When a build list changes, `darwinxref loadIndex` reloads it.

`darwinxref environment` also builds the compiler flags: `RC_CFLAGS` is `RC_NONARCH_CFLAGS` followed by one `-arch` for each processor of `RC_ARCHS`, and darwinxref rebuilds it so even when a build list sets `RC_CFLAGS` itself. Apple's build put the flags in the other order, which a diff in Ruby's build expects ([D105](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d105)).

A project's entry in a build list names its dependencies by kind. This is part of xnu's, from `9A581.plist`:

```text
xnu = {
	dependencies = {
		build = (
			adv_cmds,
			awk,
			bash,
			bootstrap_cmds,
			cctools,
			...
		);
		...
	};
	version = 1228;
};
```

`build` names the tools the build runs: the shell, `make`, the compilers. `header` names the projects whose headers it includes. `lib` and `staticlib` name the dynamic and static libraries it links. `run` names what it needs at run time. darwinbuild installs the full Root of every `build`, `run`, `lib` and `staticlib` dependency, and of the `lib` and `run` dependencies of those in turn, and only the headers Root of a `header` dependency.

Apple's lists are not always complete, and a missing dependency is one of the commonest causes of a failed build. darwinbuild then builds without the missing project's files, or with Apple's older copy left in the BuildRoot by an earlier build, and the compiler stops on a header that is not there, such as `IOKit/storage/IOBDMedia.h` ([D18](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d18)). The fix is either to put the files into the BuildRoot or to add the dependency to `9A581.plist`; [The rules](rules.md) says which comes first.

### One build, step by step

`darwinbuild <project>` then takes these steps:

1. It asks darwinxref for the project's version, the project whose source an alias uses, and the target and configuration the build list names, if any.
2. It looks in `Sources/` for the source, an unpacked folder `<project>-<version>` or a tarball, and copies it into the BuildRoot, under `SourceCache/<project>/`. It would download the tarball from the build list's source sites if it were not there.
3. It picks the build tool: `xcodebuild` if the source has an Xcode or Project Builder project, `make` otherwise.
4. It installs Roots into the BuildRoot: the `files` project, which lays out the folders of a Mac OS X volume, `bash` and what bash needs, and then every dependency, followed by the headers of the `header` dependencies. For an Xcode project it also installs its copy of the host's Xcode (below).
5. It writes a build script, `build-<project>-<version>~N.sh`, which clears every environment variable, sets `PATH` and the build list's settings, and runs `make install` or `xcodebuild install` with four folders: `SRCROOT`, the source; `OBJROOT`, the object files; `SYMROOT`, the unstripped products; and `DSTROOT`, an empty folder the project installs into.
6. It mounts `devfs` inside the BuildRoot, so that `/dev/null` and the terminals exist there, and runs the script with `chroot`, so that the build sees the BuildRoot as `/`. Everything the build prints goes to `Logs/<project>/<project>-<version>.log~N`.
7. If the build succeeds and `DSTROOT` is not empty, it registers the installed files with darwinxref and copies `DSTROOT` to `Roots/<project>/<project>-<version>.root~N` and `SYMROOT` to `Symbols/`.

```mermaid
flowchart TD
    A["darwinbuild project"] --> B["darwinxref: version,<br/>dependencies, settings"]
    B --> C["copy the source from Sources/<br/>into the BuildRoot"]
    C --> D["install the dependencies' Roots:<br/>ours if built, else Apple's"]
    D --> E["install the header<br/>dependencies' headers"]
    E --> F{"Xcode project?"}
    F -->|yes| G["install darwinbuild's<br/>copy of Xcode"]
    F -->|no| H
    G --> H["chroot into the BuildRoot:<br/>make or xcodebuild install"]
    H --> I{"succeeded, and<br/>DSTROOT not empty?"}
    I -->|yes| J["Roots/project/project-version.root~N"]
    I -->|no| K["only the log"]
```

### Ours before Apple's

When darwinbuild installs a dependency, it first looks in `Roots/<project>/` for a Root it has built itself of the version the list names. It takes the one with the highest number, unless the same one is already installed. Only when there is none does it unpack Apple's Root from `Roots/.DownloadCache/`, where [scripts/stage-roots](https://github.com/nyg/PowerDarwin/blob/master/scripts/stage-roots) put it, or download it from the build list's `binary_sites`, the dead `src.macosforge.org`. If no build in the inheritance chain has the Root, it stops with `ERROR: could not find root`, which [D3](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d3) avoids by staging an older Root.

So the build environment turns from Apple's into ours project by project. Once our libSystem is built, every later build links against it and runs on it. This is also how our files are tested before any image exists: without [D20](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d20), a bug in our `/bin/sh` shows as ncurses failing to build.

### The `~N` numbers

`N` counts the attempts at one project and version: it is one more than the highest number already in `Logs/`, `Symbols/`, `Headers/` or `Roots/` for that project and version. A failed build leaves a log and no Root, so the Roots of one project may be numbered `root~1`, `root~3`, `root~6`. The book names Roots this way when it matters which build was tested, such as CF `root~5` and `root~6` or OpenSMU `root~7`; the logs of those builds are not published. The project's scripts always take the latest, through [scripts/latest-root](https://github.com/nyg/PowerDarwin/blob/master/scripts/latest-root) `<folder> <project>`, where the folder is a build folder's `Roots` or `Headers`. `N` starts again at 1 for each version, so the script takes the highest version first, and in it the highest `N`:

```sh
scripts/latest-root ~/9L30/Roots xnu
```

### Options

- `-headers` runs the project's `installhdrs` step instead of `install`, and keeps the result in `Headers/<project>/` as `<project>-<version>.hdrs~N`. Projects whose headers are needed before they can be built, or before their dependants can, are built this way earlier in the order: launchd's libraries, whose headers shell_cmds needs and no archived Root carries ([D5](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d5)), IOHIDFamily and IOUSBFamily, Security's 32 parts ([D48](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d48)).
- `-target=<name>` builds one target of the Makefile or Xcode project instead of the default one. It builds a part of a project whose other parts need something closed, launchd without SystemStarter ([D21](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d21)) and Tcl without Tk ([D71](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d71)), or do not build for the architectures the part needs: mDNSResponder's library without its daemon, which does not compile for `ppc64` ([D11](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d11)).
- A version after the project's name builds that version instead of the list's. `darwinbuild IOATABlockStorage 130.3.1` builds Panther's driver in place of Leopard's unpublished one ([D40](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d40)).
- A build list entry may also name a `configuration`, which darwinbuild passes to `xcodebuild -configuration`; [D51](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d51) builds Security in Apple's own `Darwin` configuration this way.

## Fat binaries

Apple's `9A581.plist` sets `RC_ARCHS = "ppc i386"` for every build, so most projects build each program twice, for PowerPC and for Intel, and join the two into one fat binary: a Mach-O file with one slice per processor, which `lipo -info` lists. Some entries name four: libSystem, CoreFoundation and Security come out of Apple's build for `ppc7400 ppc64 i386 x86_64`, 32- and 64-bit on each processor (`ppc7400` is the G4's 32-bit PowerPC). This project builds for PowerPC only ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)): its copy of `9A581.plist` sets `ppc` for every build, and `ppc ppc64` where Apple's names four, so `ppc64` stays wherever Leopard has it, but for CFOpenDirectory and OpenDirectory ([D128](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d128)) and X11proto and X11libs ([D134](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d134)), built for `ppc` alone. The same deviation sets the builds that name their architectures themselves instead of reading `RC_ARCHS`: three scripts of this project, CF's `BuildCFLite` and ruby's Makefile. Where a project is linked by others that have `ppc64`, its entry can add `ppc64` too, as for LDAPFramework and Kerberos ([D74](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d74)), and for SystemStubs, whose `libSystemStubs.a` gcc links into every program ([D110](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d110)). gcc and gcc_42 are built for `ppc` alone, without the Intel cross compilers that `ppc i386` adds ([D100](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d100)). A PowerPC Mac uses only its own slice of each file, and the comparisons with Apple's binaries read the `ppc` slice of both. On an Intel build machine, the build environment keeps an `i386` slice of most projects as well, and the image does not ([On an Intel Mac](#on-an-intel-mac)).

## What a build records

A few builds write down where and when they ran. Perl's `Configure` keeps the host name and the user who ran it, from `hostname` and `logname`, in `Config_heavy.pl` and `CORE/config.h`; Vim's `Makefile` writes "Compiled by" from `logname` and `hostname`; Samba's build writes "Built on" from `uname -a` into `smbd` and `vfstest`; and lsof's `Makefile` puts `uname -n` and `uname -a` into what `lsof -v` prints. These and others, the kernel, OpenSSL and libSystem among them, also record the date of their build. Leopard's Perl says `_www@b68.apple.com`: Apple's build machine and the account that ran its builds.

darwinbuild clears every environment variable and sets `LOGNAME` and `USER` to `root` (above), but neither reaches what these builds read. `logname` asks the kernel for the session's login name, which `sudo` leaves as that of the user logged in to the build machine; the host name is the build machine's own, often with its network's domain; and dates are in the zone of the BuildRoot's `/etc/localtime`, which system_cmds' Root links to `US/Pacific`.

So every build of an image runs in UTC, under neutral names ([D125](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d125)). The build list sets `TZ = UTC` for every project, as it sets `RC_ARCHS`, and [scripts/run-darwinbuild](https://github.com/nyg/PowerDarwin/blob/master/scripts/run-darwinbuild) `<build folder> <darwinbuild argument>...` runs darwinbuild with the build machine's host name set to `powerdarwin.invalid`, and in a session of its own whose login name is `root`. No host can be named in `.invalid`, a top-level domain set aside for names that must not resolve (RFC 2606). configd names the machine again when the network changes or a DHCP lease is renewed. It takes a host name from the system's settings before one from DHCP or DNS, and reads it from its dynamic store, under `Setup:/System`. The script puts `powerdarwin.invalid` there too, so a renewal during a long build keeps it. When darwinbuild ends, the script sets both back, and it fails the build if something else changed the host name meanwhile. It writes neither to disk, so the name lasts only until the next start in any case. It forwards an interrupt to darwinbuild's session, which no terminal reaches. `build-image` runs every build through it.

With these settings, the programs that record who built them name the user `root` and the host `powerdarwin.invalid`, and every build time they record is in UTC. Perl's configuration records `cf_email='root@powerdarwin.invalid'`; `vim --version` says `Compiled by root@powerdarwin.invalid`; `lsof -v` says it was constructed by and on `root@powerdarwin.invalid`, with `Darwin powerdarwin.invalid` in its system information; and `smbd` and `vfstest` say they were built on `powerdarwin.invalid`. The kernel's version string ends `UTC 2026; root:xnu-1228.15.4.obj/RELEASE_PPC`, and OpenSSL and libSystem record their dates in UTC too. `make-release` finds none of the build machine's names in the image.

## darwinbuild's copy of Xcode

The BuildRoot's `/System/Library/Frameworks` holds the frameworks being built: our CoreFoundation, our IOKit. Xcode itself needs Apple's closed frameworks, at the versions installed on the host. Both cannot be at the same path, so darwinbuild's `installXcode31` copies Xcode to a place of its own.

It finds every file that `xcodebuild` loads, by following `otool -L` from library to library, packs them with `cpio`, and passes the stream through `sed` before it unpacks it into the BuildRoot. The `sed` rewrites, among others, three paths wherever they appear, in file names and inside the binaries: `/System` becomes `/XCD/SY`, `/Developer` becomes `/XCD/loper`, and `/usr/lib` becomes `/XCD/lib`. Each new path has exactly as many letters as the old one, so that a path inside a compiled program keeps its length and the program still runs. That is the origin of the odd names: Xcode's private frameworks are in `/XCD/SY/Library/Frameworks`, and its tools in `/XCD/loper/usr/bin`. darwinbuild then links the compilers and tools there, `gcc`, `mig`, `strip` and the others, to `/usr/bin` of the BuildRoot, where the Roots of the release's toolchain installed them, and sets `DEVELOPER_DIR=/XCD/loper`.

The copy leads to five deviations: three from settings Xcode derives from the rewritten paths, two from what the copy leaves out:

- Xcode's default for `SYSTEM_LIBRARY_DIR` becomes `/XCD/SY/Library`, so frameworks are installed there and named after it: without D25, IOKitUser installs its framework there, under the install name `/XCD/SY/Library/Frameworks/IOKit.framework/Versions/A/IOKit`. `9A581.plist` sets `SYSTEM_LIBRARY_DIR = /System/Library` for every build ([D25](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d25)).
- `APPLE_INTERNAL_DEVELOPER_DIR` becomes `/AppleInternal/XCD/loper`, where nothing is installed; `9A581.plist` sets it back to `/AppleInternal/Developer` ([D78](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d78)).
- `SYSTEM_DEVELOPER_DIR` becomes `/XCD/loper`, and jam and IOPCCardFamily install there what Apple's Roots hold under `/Developer`: `Private/jam`, and a sample driver under `Examples`. `9A581.plist` sets it back to `/Developer` for IOPCCardFamily, and gives jam its `INSTALL_PATH`, `/Developer/Private`: jam's target is built by Xcode's own jam, whose rules find `pbxcp` and other tools of the copy through the setting ([D184](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d184)).
- `nmedit` is not among the tools darwinbuild links, and securityd's build runs `/XCD/loper/usr/bin/nmedit` ([D82](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d82)).
- Xcode's `copyplist` is a Ruby script, and the BuildRoot has no Ruby, so the build machine's Ruby goes into the build environment, as a build tool only ([D24](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d24)).

darwinbuild puts two more tools into the BuildRoot. When there is no `ditto`, it copies in a shell script of its own that stands in for Apple's closed one, and lacks one of its behaviours ([D99](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d99), below). It also copies the host's `dsymutil` into the BuildRoot, where it crashes on every binary.

### A debug-symbol tool that crashes (D7)

`dsymutil` collects a binary's debugging information into a separate `.dSYM` bundle. darwinbuild copies the build machine's own, from Xcode 3.1.4, into the BuildRoot, and there it crashes on every binary, as Andrew-R first reported ([RESOURCES.md](https://github.com/nyg/PowerDarwin/blob/master/RESOURCES.md)), though it works outside. xnu's build stops on it:

```text
Bus error /usr/bin/dsymutil --arch=ppc …/mach_kernel.sys
make[2]: *** [do_build_mach_kernel] Error 138
```

Exit status 138 is 128 plus signal 10, `SIGBUS`. An empty `.dSYM` is not enough, because xnu's build then runs `lipo` on the file that should be inside it:

```text
lipo: can't open replacement file: …/mach_kernel.sys.dSYM/./Contents/Resources/DWARF//mach_kernel.sys
```

The fault is in the build environment, so the fix goes there, as rule 2 asks first ([The rules](rules.md)). [D7](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d7) renames the copy `dsymutil.real` and puts a small script, [env/dsymutil](https://github.com/nyg/PowerDarwin/blob/master/env/dsymutil), in its place. It puts a copy of the input binary, thinned to the requested architecture, where the debug file would be, so that later steps still find a file, and exits 0. Only the debug bundles are affected, never the binaries the image holds.

## Staging

### Sources

[scripts/stage-sources](https://github.com/nyg/PowerDarwin/blob/master/scripts/stage-sources) `<host> [--folder=<build folder on host>] <project>[=<version>]...` puts sources on the build machine, and `--here=<build folder>` in place of the host does the same on the build machine itself:

1. It finds the project's version in `manifest/9L30.tsv`, or takes the one given as `<project>=<version>`.
2. It checks the tarball's SHA-256 against `manifest/9L30.sha256` with [scripts/check-sha256](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-sha256), and stops if it differs or is not recorded. Then it unpacks the tarball from `sources/` into a temporary folder, renaming its one top folder, `<project>-<project>-<version>` in a tarball from GitHub, to `<project>-<version>` ([D1](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d1)). It renames with `mv`, since the `tar` of Leopard, GNU tar 1.15.1, cannot rename as it unpacks. A project of [replacements/](https://github.com/nyg/PowerDarwin/blob/master/replacements/), such as OpenSMU, has no tarball and is copied from there. Such a project is not in `manifest/9L30.tsv`, so its version is always given, as `OpenSMU=1.0` ([D81](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d81)).
3. It copies each folder that `patches/<project>-<version>/replacements` names, one per line with the path it goes to, from `replacements/` into the project's tree, and stops if that path is already in the source: XDarwin, X.Org's X server, goes into X11server's kdrive tree as `hw/darwin` ([D145](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d145)).
4. It applies each patch in `patches/<project>-<version>/`, in order, with `patch -p1`.
5. It touches the files named in that folder's `touch` file, so that `make` rebuilds what is generated from them ([D20](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d20)).
6. It sends the result over SSH as a `tar` stream into `~/9L30/Sources/`, or into the `Sources/` of the build folder that `--folder` names, without the extended attributes a current Mac adds to files, or, with `--here`, moves it into that build folder's `Sources/`. Either way it replaces an older copy. For this script, `stage-roots` and `prepare-buildroot`, the build folder on the host is absolute, or relative to the home folder there, with or without `~/` or `$HOME/` in front.

darwinbuild then finds an unpacked folder in `Sources/` and never downloads the source, and the patches are applied once, by the repo, rather than by darwinbuild's own patch mechanism.

### Roots

[scripts/stage-roots](https://github.com/nyg/PowerDarwin/blob/master/scripts/stage-roots) `<host> [build folder on host]` copies the Roots and headers Roots chosen in `manifest/9L30-roots-used.tsv`, at most one of each per project, into `~/9L30/Roots/.DownloadCache/` on the build machine, or into the build folder given, and reports any that is missing from `roots/`. It first checks the SHA-256 of each against `manifest/9L30-roots.sha256`, and copies nothing if one differs. `stage-roots --here=<build folder>` copies them on the build machine itself.

## Preparing the BuildRoot

Some fixes are files that darwinbuild does not put into the BuildRoot: a header no Root carries, a stub library, a tool a build calls without listing it. A file copied in by hand can be undone by a Root installed later: darwinbuild installs our CF Root over a `CFBase.h` copied in from the SDK, and kext_tools then fails to build, so that fix is a patch to CF instead ([D16](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d16)). [scripts/prepare-buildroot](https://github.com/nyg/PowerDarwin/blob/master/scripts/prepare-buildroot) makes each of the others a step that can be checked and repeated:

```text
prepare-buildroot <ssh host> [--check] [--folder=<build folder on host>] [step...]
prepare-buildroot --here=<build folder> [--check] [step...]
```

Each step is named after its deviation, such as `D6` or `D82`, and `plist` copies the nine build lists of `manifest/plists` into `.build/` and reloads each one that changed with `darwinxref loadIndex`; that one step carries every row that changes the build list, such as [D100](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d100)'s and [D110](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d110)'s architectures. With no step named, it runs them all, in this order:

```text
plist D163 D4 D5 D6 D7 D8 D9 D10 D13 D14 D15 D18 D19 D24 D30 D36 D37 D40 D49 D59 D60 D64 D67 D70 D73 D82 D89 D94 D97 D98 D99 D126 D153
```

The script needs the BuildRoot mounted. `-init` only creates the disk image, and darwinbuild attaches it at its first build, so `prepare-buildroot` can run only after one darwinbuild run, and, once a restart of the build machine has detached the image, only after the next one, or after `sudo hdiutil attach .build/buildroot.sparsebundle -readwrite -owners on` in the build folder; otherwise it stops with `no build environment at …/BuildRoot: run darwinbuild once to make and mount it`. On an Intel build machine a restart needs nothing more, since the kernel finds Rosetta in the build environment by its path ([On an Intel Mac](#on-an-intel-mac)).

On the current Mac it gathers what the steps need: `env/`, `replacements/`, the build list, and three inputs it makes there from files only the current Mac has: [D37](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d37)'s header, taken from Panther's SCSI family tarball; [D49](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d49)'s parser, generated with ANTLR, which needs Java 6 or later; and [D73](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d73)'s four Carbon headers, each from a tarball whose SHA-256 it checks first. It copies all of it into a temporary folder on the build machine, made there with `mktemp` and refused unless its name is `/tmp/prepare-buildroot.` and six letters or digits, and runs itself there with `sudo`. Before it unpacks a Root of `Roots/.DownloadCache`, such as D4's OpenSSL, it checks the Root's SHA-256 against `manifest/9L30-roots.sha256`. With `--here`, on the build machine, it gathers the same into a temporary folder there: D37's and D73's files from the tarballs in `sources/`, and D49's parser from `inputs/antlr2`, which `download-kit` made with Java on the current computer, since Leopard's Java on PowerPC is version 5 and ANTLR's `antlr.jar` needs version 6.

There, each step compares what it would install with what is in place, file by file with `cmp`, and prints one line per file or folder, after the step's name:

- `in place` when the file or folder is already right, and the step does nothing;
- `installed`, `copied`, `unpacked`, `linked`, `made empty` (D70's and D153's order files) or `built` when it has just put it there, and `copied and loaded` for the `plist` step;
- with `--check`, without changing anything, `missing` or `differs` for a file, and `<n> of <m> files differ or are missing` for a folder or a Root;
- `waiting` when its input does not exist yet or holds no files, because a project must be built or staged before it, such as launchd's headers for D5; the script is simply run again after that build.

Some steps put in what Apple's Roots lack or get wrong:

- [D6](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d6): [env/arch](https://github.com/nyg/PowerDarwin/blob/master/env/arch), which prints `ppc`, replaces the `arch` of system_cmds' Root, which prints `Power Macintosh` and breaks `mig` (`gcc-4.0: Invalid arch name : Power`).
- [D9](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d9): Libinfo and UserNotification use Apple's old Project Builder makefiles, whose tools come from project_makefiles, built from source and put into the BuildRoot before them.
- [D10](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d10): CarbonCore's headers, such as `MacTypes.h`, come from a 9G55 Root, as headers only, since no source exists for that version.

Three steps put in stand-ins for tools that the BuildRoot lacks or that differ from Apple's: [env/dtrace](https://github.com/nyg/PowerDarwin/blob/master/env/dtrace), which only writes headers whose DTrace probes do nothing ([D97](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d97)); [env/sw_vers](https://github.com/nyg/PowerDarwin/blob/master/env/sw_vers), which prints 10.5.8 and `9L30` for Perl's build ([D98](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d98)); and [env/ditto](https://github.com/nyg/PowerDarwin/blob/master/env/ditto), darwinbuild's `ditto` script with the one change that Python's build needs ([D99](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d99)). Three steps build their files inside the BuildRoot, with its own compiler: the sandbox and quarantine stub libraries of [D13](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d13) and [D15](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d15), and D49's `libantlr2c++.a`. A step that is in place does nothing, so the script can be run again at any time: after the build that unblocks a waiting step, or after a build whose Roots may have overwritten a step's file.

On an Intel build machine, the `D163` step puts Rosetta and the `uname`, `machine` and `arch` that print what a PowerPC Mac prints into the BuildRoot, and removes the Intel slice from the compiler drivers, from Apple's `tconf`, from Apple's `nm`, `otool` and `size`, so that they show a file's PowerPC slice as on a G5, and from Apple's `xsltproc` and `distccd`, which load our PowerPC-only libraries ([On an Intel Mac](#on-an-intel-mac)). The build order runs it after bootstrap_cmds, the first build; before X11libs, once `build -loadonly X11libs` has installed X11libs' dependencies, Apple's `xsltproc` among them; and again after gcc and gcc_42, whose Roots bring fat drivers back. On a PowerPC Mac it does nothing.

```mermaid
flowchart LR
    BR[BuildRoot] --> UB["usr/bin<br/>arch D6, dsymutil D7,<br/>ruby D24, java D49, python D64,<br/>sw_vers D98, ditto D99"]
    BR --> US["usr/sbin<br/>dtrace D97"]
    BR --> UI["usr/include<br/>Carbon headers D73"]
    BR --> ULI["usr/local/include<br/>D8, D59, D94"]
    BR --> ULL["usr/local/lib<br/>stubs D13, D15, ANTLR D49,<br/>order files D153"]
    BR --> KF["Kernel.framework headers<br/>D30, D36, D37, D40, D60"]
    BR --> FW["other frameworks<br/>D24, D60, D64, D67, D89, D126"]
    BR --> XCD["XCD/loper/usr/bin/nmedit<br/>D82"]
    BR --> AI["AppleInternal/OrderFiles<br/>D70"]
    BR --> R["Roots and headers Roots<br/>D4, D9, D10, D14, D18, D19"]
    BF["build folder"] --> H["Headers/launchd<br/>D5"]
    BF --> P[".build/ build lists<br/>plist"]
```

## The build order

[manifest/build-order](https://github.com/nyg/PowerDarwin/blob/master/manifest/build-order) lists every build of an image, in order, 356 steps, one per line, and the sources to stage that no build names:

- `build <arguments>`: one darwinbuild run, with darwinbuild's own arguments, such as `build -target=embedded launchd` ([D21](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d21)) or `build IOATABlockStorage 130.3.1` ([D40](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d40)).
- `build -loadonly <project>`: a darwinbuild run that only installs the project's build dependencies into the BuildRoot, and builds nothing (below).
- `prepare <step>...`: steps of `prepare-buildroot`, at the place in the order where the builds need them, such as `prepare D82` just before securityd.
- `firmware <project> <version>`: a firmware that is assembled, not built by darwinbuild. The one there is, OpenFWWF 5.2, is [scripts/assemble-openfwwf](https://github.com/nyg/PowerDarwin/blob/master/scripts/assemble-openfwwf)'s work, with the `gcc` 4.0 that the order has built ([D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130)).
- `stage <project> <version>`: a source to stage that no build names, not counted as a step: CarbonHeaders 18.1, from which `make-test-image` installs headers, and openfwwf 5.2, from whose source `make-test-image` collects the notices.

The order follows darwinbuild's logs of the project's builds. darwinbuild keeps a log of every run, with its date, its arguments, the Roots installed in the BuildRoot and its exit status, 387 in all; the order keeps the runs that succeeded, in the order they ran, and puts each `prepare` step where the builds need it. With every fix in the repo, each project needs only its successful build, and the order differs from the runs in a few ways:

- Each project is built once, with every fix in place; launchd, system_cmds and pam_modules are built twice (below). CF comes before IOKitUser, launchd and kext_tools, which need its `CFBase.h`, the one that includes CarbonCore's `MacTypes.h` ([D16](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d16)), and before autozone and ICU, which list it among their build dependencies. It links Apple's archived ICU, objc4 and autozone Roots, whose libraries have the same install names, versions and exported symbols as ours on `ppc` and `ppc64`. Libsystem comes after all its parts, with D46's Libinfo and D65's `libdns_sd.a`, and SystemStubs with [D110](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d110)'s architectures. launchd is built before the projects that use it and again after securityd; the image's launchd is the second.
- Kerberos comes after LDAPFramework: [D74](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d74) builds both with `ppc64`, and a Kerberos with `ppc64` needs an LDAP library that has it. OpenSSH, which links Kerberos, follows it.
- OpenSSL is built once, after SystemStubs, so that the stub it carries comes from our archive ([libSystem, dyld and CoreFoundation](../system/libsystem.md#systemstubs)); the builds before it link Apple's OpenSSL Root of the same version, which [D4](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d4) puts into the BuildRoot.
- The order has no `darwinbuild -headers securityd`. No project includes securityd's headers, and the run would need libsecurity_agent, one of the build dependencies that [D48](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d48) gives securityd and that darwinbuild installs even for `-headers`; libsecurity_agent has no archived Root and is built later in the order.
- darwinbuild installs a project's build dependencies before every run, before it knows whether the build will succeed, and leaves them in the BuildRoot. So a build can rely on Roots that an earlier run installed, a failed build or a `-headers` run among them. Libnotify includes `servers/bootstrap.h`, which only the full Root of launchd_libs holds, and finds it in Apple's launchd_libs Root, installed by the dependencies of `darwinbuild -headers launchd`; and D6's `arch` stays in place because Apple's system_cmds Root, which would replace it, comes in the same way before the `D6` step. Each of darwinbuild's logs lists the Roots installed in the BuildRoot when the run began, so the runs that installed Roots and are not in the order are known. The order replays each of them, at its place, as `darwinbuild -loadonly <project>`, which installs the same dependencies and stops: 23 such lines, with bootp's (below).
- IOKitUser copies a display header from AppleDisplays, and needs a `CFBase.h` that includes `MacTypes.h`, our CF's, for `kNilOptions`. Its entry in the build list names neither project, so darwinbuild would install neither for it; [D114](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d114) adds both to it.
- The everyday tools gnuzip, awk, gnutar, file, lsof, top and curl come after DarwinTools: no build before them needs them. gnuzip leads them, as gnutar, file and lsof list it among their build dependencies. top's entry does not name CF, IOKitUser or ncurses, whose libraries it links, and curl's names no dependency at all, though it links OpenSSL, zlib, Kerberos and libresolv: both build against what the earlier builds left in the BuildRoot, which at the end of the order holds all of them.
- The commands from gnudiff, patch_cmds, groff and man to rsync, zip, screen and nano follow them, for the same reason. gnudiff leads them, as patch_cmds, groff, bind9, rsync, screen and nano list it among their build dependencies, and libtelnet comes just before remote_cmds: `telnet` links its static library, and built from source it takes the place of Apple's archived Root, whose code would otherwise go into our `telnet` (rule 5). `man`'s `configure` writes into `/etc/man.conf` the paths of the formatters, the pager and the compressors it finds in the BuildRoot, which at that point holds groff, less, gzip and bzip2, so the file is the same as Leopard's.
- OpenDirectory follows: `prepare D126`, CFOpenDirectory, OpenDirectory, then system_cmds and pam_modules a second time, and bootp, whose `bootpd` needs OpenDirectory; at bootp's earlier place in the order, `darwinbuild -loadonly bootp` installs its dependencies, for the builds that follow it. CFOpenDirectory needs DirectoryService, built late, while most projects need system_cmds, so system_cmds' earlier build leaves out `passwd` and `chpass`, and pam_modules' earlier build `pam_securityserver`, and their later builds, the ones on the image, have them ([D42](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d42), [D44](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d44)). OpenDirectory's entry does not name CFOpenDirectory, which it links, but darwinbuild installs the libraries of each build dependency too, and system_cmds, one of OpenDirectory's, lists CFOpenDirectory among its libraries.
- OpenBCM43, the Wi-Fi driver, and its firmware come next ([D129](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d129), [D130](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d130)): no build needs either, and the firmware is assembled with the order's `gcc`.
- X11's headers, build tools and libraries follow, X11proto first: X11misc and X11libs regenerate their `configure` scripts with X11proto's autoconf macros and find its packages through its `pkg-config` ([D133](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d133), [X11](../system/x11.md)). No other build lists one of the six among its dependencies, so `build-image --without-x11` can leave them out (below).
- The rest of Leopard's commands that build from open source come after X11, from srm to autofs ([Mail, printing, NFS and FTP](../system/mail-printing-nfs.md)): no build before them needs them, and X11libs, which lists libxml2 and libxslt, builds before them, against Apple's archived Roots of the two. libxml2 comes before libxslt and xar, which get it as a build dependency ([D160](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d160)), postfix before procmail ([D159](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d159)), and `prepare D153` just before tidy.

[scripts/build-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/build-image), run as root on the build machine from an unpacked kit, then does everything:

1. It checks the machine: a PowerPC Mac, Leopard 10.5, Xcode 3.1.4 and 40 GB free.
2. It checks the SHA-256 of every source and Root in the kit against `manifest/`, with Python 2.5's `hashlib`, since Leopard has no `shasum`.
3. It installs darwinbuild from its source in the kit, unless `/usr/local/bin/darwinbuild` is there, and makes the build folder with `darwinbuild -init 9L30`.
4. It stages every source the order names, with `stage-sources --here`, under the name of the project whose source it is (Libc for Libc_debug, configd for configd_plugins), and every Root, with `stage-roots --here`.
5. It runs each step of the order, each build through `run-darwinbuild` (above), writing its progress into `.build/build-image.progress`. The `firmware` step does not run darwinbuild: it runs `assemble-openfwwf` with the latest `gcc` Root, which builds the assembler and checks the three files it makes against `manifest/openfwwf.sha256`, and it puts them in a Root of their own, `Roots/openfwwf/openfwwf-5.2.root~1`. A failed build stops it, with the first errors of darwinbuild's log; so does a `prepare` step that says `waiting`, which here means a step placed before what it needs. Run again, it starts at the step that stopped it.
6. It runs `make-test-image`, then `check-image`, which must list only the files `make-test-image` writes ([Making the image](making-the-image.md)).

With `--without-x11`, `build-image` leaves out the build of each project that [manifest/x11-projects](https://github.com/nyg/PowerDarwin/blob/master/manifest/x11-projects) lists, X11's six, which come before the last 26 builds of the order, which take about 2 hours 30 minutes on the iMac, and logs each one as left out. It then runs `make-test-image --without-x11`, which leaves X11 out of the image ([Without X11](making-the-image.md#without-x11)), and `check-image` as before, since that checks `/usr/X11` only on an image that has it. It still stages X11's sources and Roots, and its progress file records only the steps it ran, so a later run without the option builds the six and makes the image with X11. A run with the option after one without, in the same build folder, builds nothing more and makes the image without X11: `make-test-image --without-x11` copies none of the six Roots that the folder already holds.

On the iMac, from a kit made by `download-kit` and in a build folder it made empty, `build-image` ran the steps of the order in one go, with no failure, in 13 hours 59 minutes, then made and checked the image in 11 more; the release image made from that build folder, installed with `install-image`, started on the iMac. A Leopard guest under KVM on a quad-core Intel laptop ran the 356 steps of the order in 8 hours 50 minutes, 6 hours 18 minutes of them in the builds that passed ([On an Intel Mac](#on-an-intel-mac)). With `--without-x11`, in a build folder where every other step was done, `build-image` built nothing, made and checked the image in 8 minutes 26 seconds, and `check-image` passed; the image held the same 29,638 files as one made by `make-test-image --without-x11` from the same Roots, with the same owners, modes, link targets and MD5s, and used 713 MiB.

## The projects on no image

[manifest/build-order-rest](https://github.com/nyg/PowerDarwin/blob/master/manifest/build-order-rest) is a second order, for 89 projects of Apple's list that are on no image and that no build of the first order needs: `prepare plist`, then one `build <project>` line each. Among them:

- kernel extensions: the ADB, PC Card and parallel SCSI families (IOADBFamily, IOPCCardFamily, IOSCSIParallelFamily) and their drivers, Ethernet and serial drivers such as AppleRTL8139Ethernet and AppleSCCSerial, IOFireWireIP and IOFireWireAVC, the sensor and fan drivers AppleHWSensor, AppleFan and AppleThermal, and ntfs with its `mount_ntfs`;
- build tools: autoconf, automake, bison, flex, gm4, glibtool, gperf, nasm, swig, jam, bsdmake, distcc, cvs and rcs;
- servers: apache with apr and apache_mod_fastcgi, apache1, MySQL, CyrusIMAP, mailman, SpamAssassin, amavisd and SquirrelMail;
- modules for Perl, Python and Ruby: CPANInternal, pyOpenSSL, python_dateutil, RubyGems, RubyOnRails and others;
- and usertemplate, the files of a new user's home folder, security_certificates, KerberosHelper, gssd and graphviz.

The 17 projects that another of the 89 lists as a dependency come first, each after those it lists itself: distcc, Libcpp_kext and jam before the kernel extensions that list them, gm4 before autoconf, automake and bison, apr before apache and apache before apache_mod_fastcgi. Each build then gets our Root of them, not Apple's ([Ours before Apple's](#ours-before-apples)). The other 72 follow by the size of their source, the smallest first, which leaves MySQL, the longest build, for the end.

Fourteen deviations go with these builds, ten of them in the build list alone:

- Four set a variable for one project, and change no source. AppleKeyswitch's project names the SDK of Mac OS X 10.4, and the build environment has no SDK, so `SDKROOT` is empty ([D172](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d172)). Apple's distutils links Python modules for `i386` too unless `ARCHFLAGS` says otherwise, which it does for pyOpenSSL ([D173](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d173)). rcs's makefile removes its test programs with `rm -f a.*`, which fails on the `a.out.dSYM` folder that the `dsymutil` wrapper leaves ([above](#a-debug-symbol-tool-that-crashes-d7)), so `REMOVE` is `rm -rf` ([D174](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d174)). distcc's own makefile sets `RC_ARCHS` to `ppc i386`, so `MAKEFLAGS` sets it back ([D175](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d175)).
- Three leave out what needs closed code. modemccl is built for its tool alone, since its library is written on Foundation ([D176](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d176)); KerberosHelper includes CoreServices' header in place of Carbon's ([D177](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d177)); and usertemplate's makefile no longer runs `SetFile`, one of Xcode's closed tools, absent from the build environment ([D179](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d179)).
- Three correct the build list. apr is built for `ppc` and `ppc64`, as apache, which links it, is built for both ([D178](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d178)). apache's build runs `/usr/sbin/apxs`, which apache itself installs, and apache_mod_fastcgi's reads apache's `special.mk`, so both get apache as a build dependency ([D181](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d181)): for apache darwinbuild installs Apple's archived Root, and for apache_mod_fastcgi ours. The tests of CPANInternal's Perl modules load the modules they depend on from the build environment, not from the Root being made, so CPANInternal gets itself as a build dependency, Apple's archived Root ([D182](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d182)).
- One corrects a makefile. gdbforcw's rule for a build of one architecture strips the debugger into `gdb-for-codewarror`; the rule for two, which Apple's build takes, has the name right ([D185](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d185)).
- Three answer the passage of time. jam and IOPCCardFamily install under `/Developer`, where darwinbuild's copy of Xcode sends them to `/XCD/loper` ([D184](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d184); [darwinbuild's copy of Xcode](#darwinbuilds-copy-of-xcode)). usertemplate's source comes from the archived opensource.apple.com, as its tag on GitHub lacks the folders that hold no file ([D180](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d180); [Leopard 9L30](sources-and-roots.md#the-archived-opensourceapplecom)). A test of HTTP-Proxy, one of CPANInternal's modules, fetches four pages of 2007's web and expects the status each gave then; `http_proxy` names a proxy that does not answer, and the test skips its fetches ([D183](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d183)).

`build-image --rest`, run from the kit in a build folder where `build-image` has built the image's projects, checks the kit's hashes, stages the 89 sources and runs the steps of this order, each build through `run-darwinbuild`. It asks for 10 GB free, where the first order asks for 40, and for a Root of each project that the first order builds, X11's six aside: the 89 builds take about 4 GB. It keeps its own progress file, `.build/build-image-rest.progress`, and its own log, `build-image-rest.log`; it stages no Root, since the first run staged them all, and makes no image. A failed build stops it, and run again it starts at that build. `make-test-image` and `check-image` leave the 89 Roots out, so an image made from that folder holds the same notices as one made before. A build of one of the image's projects in that folder, though, gets our Root of each of the 89 that it lists, where the first order gives it Apple's archived one: autoconf, automake, gm4 and glibtool for X11, for one ([X11](../system/x11.md)). No project of the image was built that way.

On the iMac, `build-image --rest` ran the 90 steps of this order in one go, with no failure, in 3 hours 6 minutes, 71 minutes of them in MySQL. The build folder was the image's, with no Root of the 89 in it. Its BuildRoot had served builds of them before, in another order, and each of darwinbuild's logs lists the Roots installed when its build starts. Set against the dependencies that the build list gives each build of both orders, the logs show 14 Roots that were there at the start of builds which, in a folder that has only run `build-image`, start without them: eleven of the 89 themselves, there before the first build that lists them (BerkeleyDB, CPANInternal, IOADBFamily, IOFireWireAVC, IOSCSIParallelFamily, OpenSSL096, RubyGems, SCSIHeaderInstaller, apache and graphviz) or with no build that lists it (cvs); ksh, which graphviz alone lists; and Apple's archived Roots of CPAN and gccfast, which no build of either order lists. No run was made without them.

Each of the 89 Roots was compared with Apple's archived Root of the project, of the same version for 87 and of an older one for AppleIntel8255x and TargetConfig: the list of files, and each Mach-O file with [scripts/cmp-binaries](https://github.com/nyg/PowerDarwin/blob/master/scripts/cmp-binaries). darwinbuild's receipts aside, 83 Roots hold the same files as Apple's. modemccl's lacks the library and its two headers ([D176](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d176)). autoconf's lacks its four Emacs Lisp files: its `configure` finds no `emacs` that runs, as emacs is not built and Apple's loads Carbon. system_config's lacks `com.apple.Boot.plist`, which its makefile installs for `i386` alone. ruby_dnssd's has one file more, a `.require_paths`, and the two compared with an older version differ by one file and by two. Of the 384 Mach-O files that have a counterpart, all have the PowerPC architectures of Apple's but apr's four, which add `ppc64` ([D178](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d178)); 383 export the same symbols and 377 import the same. The seven that differ, in their PowerPC code:

- AppleADBButtons calls `IOHIKeyboard::stop` where Apple's calls `IOService::stop`. IOHIDFamily 258.14 gives `IOHIKeyboard` a `stop` of its own, which version 258.1 lacks, and Apple's Root is that of build 9A581, older than both.
- IOPCCardFamily imports `IOPCIDevice::callPlatformFunction`, in its two forms, `IOPCIDevice::powerStateWillChangeTo` and `IOPCI2PCIBridge::setDeviceASPMState`, and Apple's imports `IOPCIBridge::_RESERVEDIOPCIBridge2`. IOPCIFamily 110 declares the four, the last in that reserved place; version 103, of build 9A581 as Apple's Root is, declares none.
- `IOFireWireAVCLib`, the plug-in of IOFireWireAVC, imports `sysctlbyname`, and Apple's does not. Its source asks eight times whether it runs under Rosetta, with `IF_ROSETTA` and `ROSETTA_ONLY` of xnu's `libkern/OSCrossEndian.h`, which call `sysctlbyname` in PowerPC code, in every xnu of Mac OS X 10.5. Apple's file makes no such call; the cause was not found.
- TargetConfig's `tconf` does not import `strdup`, and Apple's does: Apple's Root is of an older version.
- apache's `mod_ssl.so` does not import `__error` and `memcpy`, and Apple's does. Ours holds the scanner that the source ships, `ssl_expr_scan.c`, and Apple's one that a later flex wrote: it says `out of dynamic memory in ssl_expr_yy_create_buffer()` where ours says `out of dynamic memory in yy_create_buffer()`. The makefile runs flex when `ssl_expr_scan.l` is newer than the scanner, and every file of GitHub's tarball has the same date.
- gdbforcw's `gdb-for-codewarrior` imports `strcoll` and `strncmp`, where Apple's imports `setjmp` and `longjmp` and exports a `strncmp` of its own, the one export that differs. Three tests of its `configure` scripts decide this, for a working `strncmp`, a working `strcoll` and `sigsetjmp`; each answers no when it cannot run its test program, as in a build for another architecture than the build machine's, and Apple's is built for two. In this build each ran and answered yes.
- graphviz's `gvpr` imports `malloc`, `calloc`, `realloc` and `free`, where Apple's imports `sbrk`, `creat`, `getenv`, `getpid` and `strcpy`: Apple's holds graphviz's own allocator. A test program of the build, `tools/vmalloc/features/vmalloc`, chooses: it defines a `malloc` and sees whether `strdup` calls it. In this build it did not, and the build recorded `stuck with standard malloc`; why Apple's chose the other way was not found.

Eight more projects of Apple's list, whose binaries in Leopard link nothing closed, are not built:

- netinfo includes `netinfo/ni_prot.x` and `netinfo/nibind_prot.x`, which no project of the list installs.
- gnuserv's build runs `emacs`, which is not built.
- efax uses `CFNotificationCenter`, which CF-Lite does not have.
- svk needs subversion, which is not built and has no archived Root.
- ChatServer's makefile builds four libraries for `ppc` and for `i386` and joins the two with `lipo`; the build has no Intel compiler ([D100](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d100)).
- gccfast builds gcc 3, whose first-stage compiler stops in Leopard's headers: `/usr/include/stdlib.h:283: error: parse error before "__OSX_AVAILABLE_BUT_DEPRECATED"`.
- AppleDisplays 1151.0.0 and AppleUSBAudio 264.2.17 have no source: neither Apple's GitHub nor the archived opensource.apple.com has these versions.

## Andrew-R's patch

In July 2026, Andrew-R described on MacRumors his own darwinbuild builds of Darwin 9 for PowerPC, 102 projects, with a patch to darwinbuild's `Darwin9` branch ([reference/andrew-r/](https://github.com/nyg/PowerDarwin/blob/master/reference/andrew-r/README.md)). His patch points the build lists, the sources and the Roots at a new host, macos-powerpc.org, in place of the dead macosforge sites, and changes the link darwinbuild makes for an alias project's source.

This project does without the patch, and runs darwinbuild unchanged, in the way his thread first described: the build lists are copied into `.build/` before `-init`, the sources are staged into `Sources/`, and the Roots, downloaded from the Wayback Machine, into `Roots/.DownloadCache/`, so darwinbuild never needs a site at all. macos-powerpc.org's `Roots/` folder was empty when the project looked. His thread also reported three problems this build has, and was the first to report the last two: the `arch` script of the build environment ([D6](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d6)), which he fixed the same way, the crash of `dsymutil` ([D7](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d7)), and the header `IOBDMedia.h` that diskdev_cmds lacks ([D18](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d18)), which he copied from the SDK. For `arch` he also linked PureDarwin's [DarwinBuild troubleshooting page](https://web.archive.org/web/20090428161234/http://www.puredarwin.org/developers/darwinbuild/troubleshooting), archived in April 2009, where a script that runs `uname -p` replaces an `arch` that cannot load Foundation. The patch file carries no licence, so the repo keeps only its description and its SHA-256.

## Where to look

- [README.md](https://github.com/nyg/PowerDarwin/blob/master/README.md), "Build it" and "Layout".
- Scripts: [stage-sources](https://github.com/nyg/PowerDarwin/blob/master/scripts/stage-sources), [stage-roots](https://github.com/nyg/PowerDarwin/blob/master/scripts/stage-roots), [prepare-buildroot](https://github.com/nyg/PowerDarwin/blob/master/scripts/prepare-buildroot), [download-kit](https://github.com/nyg/PowerDarwin/blob/master/scripts/download-kit), [build-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/build-image), [run-darwinbuild](https://github.com/nyg/PowerDarwin/blob/master/scripts/run-darwinbuild).
- [manifest/build-order](https://github.com/nyg/PowerDarwin/blob/master/manifest/build-order), [manifest/build-order-rest](https://github.com/nyg/PowerDarwin/blob/master/manifest/build-order-rest) and [manifest/x11-projects](https://github.com/nyg/PowerDarwin/blob/master/manifest/x11-projects).
- [env/](https://github.com/nyg/PowerDarwin/blob/master/env/), the files the build-environment deviations install, and [env/intel/](https://github.com/nyg/PowerDarwin/blob/master/env/intel/), those of an Intel build machine.
- [reference/andrew-r/](https://github.com/nyg/PowerDarwin/blob/master/reference/andrew-r/README.md).
- Deviations: [D1](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d1) to [D7](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d7), [D9](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d9), [D10](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d10), [D16](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d16), [D23](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d23), [D24](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d24), [D25](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d25), [D78](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d78), [D82](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d82), [D114](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d114), and every row that `prepare-buildroot` names, such as [D97](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d97) to [D99](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d99); [D100](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d100), [D105](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d105), [D110](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d110) and [D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115) for `RC_ARCHS` and `RC_CFLAGS`; [D125](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d125) for the names and the time zone a build records; [D163](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d163) to [D171](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d171) for an Intel build machine; [D172](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d172) to [D185](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d185) for the projects on no image.
- In darwinbuild's `Darwin9` branch: `darwinbuild/darwinbuild.in` (one build), `darwinbuild/darwinbuild.common` (`InstallRoot`, `Download`), `darwinbuild/installXcode31` (the copy of Xcode), `darwinxref/plugins/dependencies.c` (the kinds of dependency).
- [RESOURCES.md](https://github.com/nyg/PowerDarwin/blob/master/RESOURCES.md), "Tools".
