# Everyday commands

## What you will learn

- Which of Apple's projects hold the commands on the image, from the shells and the file tools to `man`, `curl`, `tcpdump`, BIND's `dig` and the XML tools, and the daemons and periodic jobs that come with them.
- Why bash's parser and curl's manual come out of GitHub's tarballs older than Apple's, and how touching one file before the build fixes each; what tidy and libxml2 need to link, and libxml2 and libxslt to build for PowerPC alone.
- Where the image's `sw_vers` comes from, when Leopard's is closed, and why `tar` builds with one more stub of the quarantine library.
- How each command compares with Leopard's binary, and why our BIND computes SHA-1 right on PowerPC, and our `zsh` names PowerPC as its machine, where Leopard's do not.
- How far `curl` reaches over HTTPS.

## What works

The image holds the shell and the everyday commands of a Unix system, each built from Apple's source of Leopard 9L30 but for `sw_vers`, which comes from Darwin 8.0's DarwinTools ([below](#sw_vers-from-darwin-8-d121)): bash as `/bin/sh`, with `tcsh`, `zsh` and `ksh` beside it, the BSD file and process tools, `grep`, `less`, Vim, `awk`, `diff` and `patch`, `diffstat`, `hexdump` and `od`, `srm`, `bc`, `cal` and `units`, `tar`, `gzip`, `bzip2`, `zip`, `xar` and `uuencode`, `xmllint`, `xsltproc` and `tidy`, `enscript`, `cscope` and `c++filt`, `man` with groff and `info` with Texinfo, `screen`, `nano`, `cron`, `rsync`, `nc`, `telnet`, `ftp`, `mail`, `uucp` and `cu`, `tcpdump`, `curl`, BIND's `dig` and `host`, and `sw_vers`. Mail, printing, NFS and the FTP server have [a chapter of their own](mail-printing-nfs.md). syslogd writes `/var/log/system.log` and newsyslog rotates it, ntpd keeps the clock right, and `periodic` runs the daily, weekly and monthly jobs.

In QEMU's `mac99` and on an iMac G5 (`PowerMac12,1`), each command tested did a real task, with the same result on both machines; developer_cmds' were tested in QEMU only, and so were the other shells, `bc`, `cal`, `units`, `uuencode`, `mail`, `ftp`, `tcpdump`, `periodic`, `newsyslog` and the commands of the projects listed last in [How it is built](#how-it-is-built), the XML tools among them. Compared with Leopard's binaries, most have the same instructions and strings, and each difference has a known cause. `curl` speaks HTTPS only to servers that still accept TLS 1.0 and SHA-1 certificates, as Leopard's own `curl` does.

## Projects, not commands

Apple does not publish Darwin one command at a time. Each command belongs to a project, a source tarball with its own version, and a project often holds many commands: `adv_cmds` alone installs 510 files, `ps` among them. [Leopard 9L30](../method/sources-and-roots.md) explains how the build list fixes each project's version.

darwinbuild builds each project on the build machine, inside a BuildRoot filled with the Roots of its dependencies: ours where the project has built one, Apple's archived Roots otherwise ([darwinbuild and the build machine](../method/darwinbuild.md#ours-before-apples)). Most of what goes wrong in these builds comes from that environment, not from the code being built: a dependency that the build list does not name, or a generated file that `make` does not make again (below).

## The commands, by kind

### The shell and the base tools

bash 76.2, bash 3.2 with Apple's changes, is `/bin/sh`. It links libSystem and three libraries of its own: libgcc, libiconv and ncurses. file_cmds and shell_cmds are small command projects, and diskdev_cmds holds the disk tools. adv_cmds 119 installs `ps` and other BSD tools. system_cmds and text_cmds come with the console login ([Logins, accounts and passwords](accounts.md)); system_cmds is built without `arch` ([D43](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d43), below).

### The other shells

| Command | Project | Upstream |
|---|---|---|
| `tcsh`, also installed as `csh` | tcsh 60 | tcsh 6.14.00 |
| `zsh` | zsh 48 | zsh 4.3.4 |
| `ksh` | ksh 13 | ksh93s+, in AT&T's AST package of 2007-06-28 |

`/etc/shells`, which the files project installs, lists all four, as Leopard's does. tcsh installs `/etc/csh.cshrc`, `csh.login` and `csh.logout`, and zsh `/etc/zprofile`; the login files of both, like bash's `/etc/profile`, set the path with `path_helper` from `/etc/paths`. zsh's modules are in `/usr/lib/zsh/4.3.4` and its functions in `/usr/share/zsh/4.3.4`.

### Text and files

| Command | Project | Upstream |
|---|---|---|
| `grep` | grep 24 | GNU grep |
| `less` | less 20 | less 394 |
| `vim`, also installed as `vi` | vim 39 | Vim 7.2 with patches 1 to 22 |
| `awk` | awk 11 | |
| `cmp`, `diff`, `diff3`, `sdiff` | gnudiff 14 | GNU diffutils 2.8.1 |
| `patch` | patch_cmds 11 | GNU patch 2.5.8 |
| `nano` | nano 4 | nano 2.0.1 |
| `file` | file 23 | |
| `hexdump`, `od` | developer_cmds 49 | |
| `uuencode`, `uudecode` | basic_cmds 48 | |
| `diffstat` | diffstat 5 | diffstat 1.41 |
| `srm` | srm 6 | srm 1.2.8 |
| `xmllint`, `xmlcatalog` | libxml2 17.7.8 | libxml2 2.6.16 |
| `xsltproc` | libxslt 8.4.3 | libxslt 1.1.12 |
| `tidy`, `tab2space` | tidy 15.2 | HTML Tidy of 31 October 2006 |
| `enscript`, `states`, `mkafmmap` | enscript 15 | GNU enscript 1.6.4 |
| `cscope` | cscope 14 | cscope 15.6 |
| `c++filt` | cxxfilt 7 | GNU binutils of 7 February 2007 |

libxml2 and libxslt put their libraries on the image too, `libxml2.2.dylib`, `libxslt.1.dylib` and `libexslt.0.dylib`, as tidy does `libtidy.A.dylib`, for `ppc` and `ppc64`, as on Leopard. `enscript` turns text into PostScript, which a printer takes ([Mail, printing, NFS and FTP](mail-printing-nfs.md)). `srm` overwrites a file before it removes it.

developer_cmds also installs tools for programmers: `ctags`, `indent`, `unifdef`, `rpcgen`, `lorder`, `mkdep`, `vgrind`, `what`, `asa` and `error`. Of these, Leopard's base system has only `hexdump` and `od`; Xcode installs the others.

### Archives and compression

| Command | Project | Upstream |
|---|---|---|
| `tar` | gnutar 442.0.1 | |
| `gzip`, `gunzip`, `zcat` | gnuzip 25 | |
| `bzip2`, `bunzip2`, `bzcat` | bzip2 16.5 | bzip2 1.0.5 |
| `zip`, `unzip`, eight programs in all | zip 9 | Zip 2.32 and UnZip 5.52 |
| `xar` | xar 30 | xar 1.4 |

Apple's own `quarantine.diff`, among gnutar's patches, makes `tar` mark the files it extracts from a quarantined archive, through the closed quarantine library ([libSystem, dyld and CoreFoundation](libsystem.md)). On the image `tar` marks no file, as nothing on the image is quarantined: the stubbed `qtn_file_alloc` returns `NULL` ([D122](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d122), below).

### Calculators and calendars

| Command | Project | Upstream |
|---|---|---|
| `bc`, `dc` | bc 21 | GNU bc 1.06 |
| `cal`, `calendar`, `units`, `leave`, `tsort` | misc_cmds 23 | |

misc_cmds also installs the calendar files that `calendar` reads, in `/usr/share/calendar`, and the table of units, `/usr/share/misc/units.lib`.

### Processes and the system

| Command | Project | Upstream |
|---|---|---|
| `ps` | adv_cmds 119 | BSD |
| `top` | top 39 | |
| `lsof` | lsof 33 | |
| `screen` | screen 12 | screen 4.0.3 |
| `crontab`, `cron` | cron 30 | |
| `periodic`, `newsyslog` | crontabs 34 | |
| `write`, `mesg` | basic_cmds 48 | |
| `sw_vers` | DarwinTools 1, of Darwin 8.0 | |

### Manual pages

| Command | Project | Upstream |
|---|---|---|
| `man` | man 12 | man 1.6c |
| `nroff`, `tbl`, `eqn`, `refer` and the rest | groff 31 | groff 1.19.2 |
| `makewhatis`, `checknr`, `colcrt`, `getNAME` | doc_cmds 47 | |
| `info`, `makeinfo`, `install-info`, `texindex`, `texi2dvi` | texinfo 17 | Texinfo 4.8 |

`man` lays out a page with groff's `nroff`, `tbl` and `eqn`, shows it with `less`, and opens compressed pages with `gunzip` and `bzip2`. Its `configure` looks for each of them in the BuildRoot and writes the paths it finds into `/etc/man.conf`, though man's entry in the build list names none of them. At the end of the build order the BuildRoot holds them all, left there by the builds before, so the file is byte for byte the same as Leopard's.

`info` reads the manuals that GNU projects write in Texinfo, which `makeinfo` turns into Info files.

`makewhatis` reads the `NAME` line of every page and writes the `whatis` database of each folder of pages, which `apropos` and `whatis` search. The weekly job of `periodic` runs it (below).

### The network

| Command | Project | Upstream |
|---|---|---|
| `curl` | curl 42 | curl 7.16.3 |
| `nc` | netcat 7 | |
| `rsync` | rsync 35.2 | rsync 2.6.9 |
| `telnet`, `logger`, `timed` and the daemons below, 35 programs | remote_cmds 13.0.2 | |
| `dig`, `host`, `nslookup`, `named`, twelve programs in all | bind9 26.1.5 | BIND 9.4.3-P1 |
| `ntpd`, `ntpdate`, `ntpq` | ntp 37.3 | |
| `ftp` | lukemftp 11 | tnftp 20050625 |
| `tcpdump` | tcpdump 23 | tcpdump 3.9.7, on libpcap 0.9.5 of libpcap 18 |
| `mail`, also installed as `mailx`, `from`, `biff`, `msgs`, `comsat` | mail_cmds 22 | |
| `uucp`, `uux`, `cu`, `uustat` and the rest | uucp 10 | Taylor UUCP 1.07 |

`curl` is built with the same protocols and features as Leopard's, SSL, `libz`, GSS-Negotiate and LDAP among them (below). Its HTTPS has the limits of its OpenSSL ([HTTPS](#https)).

`telnet` links libtelnet, a static library of the telnet protocol's authentication and encryption, which is a project of its own in the build list, libtelnet 7. The library itself stays off the image, as Leopard ships none.

`tcpdump` captures packets through the kernel's packet filter, BPF, which libpcap opens as `/dev/bpf0` and the next ones, so it runs as root. libpcap's library and headers go on the image with it, as on Leopard.

`mail` reads and writes the mailboxes in `/var/mail`, and hands each message it sends to `/usr/sbin/sendmail`, which is Postfix's, as on Leopard ([Mail, printing, NFS and FTP](mail-printing-nfs.md)).

### Daemons

Some of these projects install daemons, which launchd starts from the job files the projects install.

- syslogd, from syslog 69.0.4 with `aslmanager` and their launchd jobs, collects the messages that programs and the kernel log, and writes them to the files `/etc/syslog.conf` names, `/var/log/system.log` first among them. `logger` writes a line into it from the shell. What the log holds after a boot is in [launchd, startup and the system log](startup.md).
- ntpd sets the clock from a time server and keeps it right. Its launchd job runs `ntpd-wrapper`, a short shell script that runs `ntpdate` once to set the clock in one step, then starts `ntpd`; [The clock, restart and power-off](clock-and-power.md) explains how it waits for the network at boot ([D83](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d83)). Leopard's Date & Time preferences, a closed program, write the server's name into `/etc/ntp.conf`, so `make-test-image` and `install-image` write that file instead, with the server chosen when the image is made or installed, and `time.apple.com` in a release image ([Making the image](../method/making-the-image.md#the-files-it-writes)).
- cron's job starts `cron` once a table is in `/usr/lib/cron/tabs`, where `crontab` puts it.
- crontabs installs `periodic` and `newsyslog` with their launchd jobs, which run them as on Leopard. `newsyslog` runs every hour: it rotates `/var/log/system.log` at midnight, keeping seven old copies compressed with bzip2, and most of the other logs that `/etc/newsyslog.conf` names once they pass 100 KB. `periodic` runs the scripts of `/etc/periodic/daily` every day at 3:15, `weekly` on Saturdays at 3:15 and `monthly` on the first of the month at 5:30, and writes their reports to `/var/log/daily.out`, `weekly.out` and `monthly.out`. The daily scripts remove old logs and files of `/tmp` and report the disks' and network's state, the weekly ones rebuild the database of `locate` and, with doc_cmds' `makewhatis`, those of `whatis`, and the monthly ones sum up the logins of the month with `ac`, from the `/var/log/wtmp` that newsyslog turned over.
- mail_cmds' `comsat`, which tells `biff` users of new mail, is off, as on Leopard, and so is uucp's job, which runs `uucico` for each call on its port.
- remote_cmds builds the daemons and the NIS tools that Leopard's does, among them `telnetd`, `tftpd`, `rlogind`, `ntalkd` and `ypbind`, with the launchd jobs of its source. They are the same files as Leopard's but tftpd's, which starts it with `-s` where Leopard's says `-i`. Each is off, as on Leopard, until its `Disabled` key is set to false or the file it waits for appears. bind9's `named` is off in the same way.

One oddity of Apple's own: ntp's launchd job file has a `DOCTYPE` line whose quotes are missing. Apple's 9A581 Root has the same line, so the file is left as built.

## `sw_vers`

`sw_vers` prints the system's name, version and build, and scripts ask it which release they run on. Perl's build does, for its deployment target ([Compilers, Perl, Python and Ruby](compilers-and-languages.md)), and so do `build-image` and `install-image`, which stop unless the version starts with 10.5. Without it, a script that calls it gets `sw_vers: command not found`.

The image's `sw_vers` is Apple's open one of Darwin 8 ([D121](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d121), below). It reads `/System/Library/CoreServices/SystemVersion.plist`, which `make-test-image` writes with `Darwin`, `9.8` and `9L30` ([Making the image](../method/making-the-image.md#the-files-it-writes)). For `-productVersion`, it prints the file's `MacOSXProductVersion` key if there is one, which Darwin 8's file set to 10.4 for scripts that take their deployment target from it, and `ProductVersion` otherwise. The image's file has no such key, so it prints `9.8`, and `build-image` and `install-image`, run on the image, stop with their message that they need Leopard, as they should.

The build environment keeps [D98](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d98)'s stand-in, which prints Mac OS X 10.5.8: it has no `SystemVersion.plist`, so this `sw_vers` would print nothing there and exit with status 1.

## HTTPS

The image's `curl`, like Leopard's, is curl 7.16.3 on OpenSSL 0.9.7l, the version of the OpenSSL 46.11 project. Its newest protocol is TLS 1.0, and it checks certificates signed with SHA-1 or MD5, not SHA-256, which OpenSSL added in 0.9.8. Its bundle of trusted certificates, `/usr/share/curl/curl-ca-bundle.crt`, is curl's own of 2007, 59 certificates, the same file as Leopard's.

HTTPS therefore works with servers that still accept TLS 1.0 and SHA-1 certificates. Current sites refuse the handshake, as they do Leopard's own `curl` ([How it is proved](#https-1)): they would need TLS 1.2, which OpenSSL brought in 1.0.1, and no project of the 9L30 build list has it.

## How it is built

Every project is built for PowerPC only, `ppc64` kept where Leopard has it ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)), but for CFOpenDirectory and OpenDirectory, built for `ppc` alone ([D128](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d128)). `make-test-image` puts each project's latest Root on the image ([Making the image](../method/making-the-image.md#the-userland)), and [manifest/9L30.tsv](https://github.com/nyg/PowerDarwin/blob/master/manifest/9L30.tsv) gives every version.

Three dependencies force an order among the shell's projects: launchd's headers are built from source before shell_cmds, since no archived Root carries them ([D5](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d5)), the OpenSSL Root goes into the build environment before file_cmds ([D4](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d4)), and bzip2 is built before ncurses ([D19](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d19)). bzip2's Root then goes on the image too.

grep, adv_cmds, less, vim, syslog and ntp each built at the first attempt, from Apple's source as published, in between 26 seconds (syslog) and 5 minutes 35 seconds (vim), with no deviation to build; ntp's `ntpd-wrapper` has one for the boot, D83.

The other commands come at the end of the build order: no earlier build needs them ([darwinbuild and the build machine](../method/darwinbuild.md#the-build-order)). None needs a closed part, but for gnutar's call into the quarantine library, which a stub answers ([below](#tar-and-the-quarantine-library-d122)).

- awk 11, gnutar 442.0.1, gnuzip 25, file 23, lsof 33, top 39 and curl 42. Six built at the first try, in 5 seconds for top to 6 minutes for curl, which its entry builds for `ppc` and `ppc64`; gnutar needs D122 to link (below).
- gnudiff 14, patch_cmds 11, man 12 with groff 31, netcat 7, rsync 35.2, zip 9, screen 12, nano 4, cron 30, bind9 26.1.5, remote_cmds 13.0.2 and developer_cmds 49. Each built at the first try, with no deviation, in less than a minute for most and 5 minutes for bind9, the longest.
- bc 21, misc_cmds 23, basic_cmds 48, mail_cmds 22, lukemftp 11, libpcap 18, crontabs 34, doc_cmds 47, tcsh 60, zsh 48 and ksh 13. Each built at the first try, with no deviation, in 6 seconds for basic_cmds to 4 minutes for zsh and 16 minutes for ksh, whose build runs 1,462 feature tests. tcpdump 23 needs D151 to configure (below), and then built in a minute and a half.

- srm 6, cscope 14, diffstat 5, cxxfilt 7, enscript 15, uucp 10 and texinfo 17, and xar 30, tidy 15.2, libxml2 17.7.8 and libxslt 8.4.3. The first seven built at the first try, in 11 seconds for diffstat to 6 minutes for cxxfilt, srm with D161 to print Apple's version (below). tidy and libxml2 need D153 to link, and libxml2 and libxslt D115's patches to build for PowerPC alone (below); libxml2 then built in 10 minutes, the longest. xar and libxslt link libxml2, so they come after it, and D160 (below) makes darwinbuild install our Root of it for them.

Three of these entries name fewer dependencies than their projects use. top's does not name CF, IOKitUser or ncurses, whose libraries it links; curl's names none at all, though its `configure` looks for OpenSSL, zlib, Kerberos' GSSAPI and LDAP, and leaves out whichever it does not find; and tcpdump's does not name OpenSSL, whose `libcrypto` it links, as Leopard's does, to decrypt IPsec's ESP. darwinbuild leaves every Root it installs in the BuildRoot, and at the end of the order all of them are there, so curl and tcpdump get the same features as Leopard's.

remote_cmds names libtelnet among the dependencies whose headers and static libraries darwinbuild installs before the build. Without our build of libtelnet, darwinbuild would install Apple's archived Root, and its code would go into our `telnet`: a prebuilt Apple binary, which [rule 5](../method/rules.md#rule-5-open-source-only-in-the-image) keeps off the image. So libtelnet is built from source just before remote_cmds, and darwinbuild takes our Root.

DarwinTools is built in the build folder of a PowerPC-only build, in a few seconds and without a warning: one `gcc -pipe -no-cpp-precomp -arch ppc -framework CoreFoundation`, then `strip`.

## What differs from Apple's

### bash's parser (D20)

Without [D20](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d20), ncurses' build fails in its install step, when our `/bin/sh` runs one of its scripts:

```text
MKhashsize.sh: line 10: unexpected EOF while looking for matching ``'
```

Line 10 of that script is ordinary shell:

```sh
TABSIZE=`grep -v '^[ #]' $CAPS | grep -v "^$" | grep -v "^capalias"| grep -v "^infoalias" | wc -l`
```

The shell reads the `#` inside the single quotes inside the backquotes as the start of a comment, swallows the rest of the line with its closing backquote, and reaches the end of the file still looking for it. That is a bug of bash 3.2, whose official fix, `bash32-001`, changes one line of the grammar in `parse.y`, so that a comment is not looked for while scanning backquotes:

```c
check_comment = (flags & P_COMMAND) && qc != '`' && qc != '\'' && qc != '"' && (flags & P_DQUOTE) == 0;
```

Apple's bash 76.2 already carries `bash32-001` to `bash32-017`, applied to its `parse.y`. But bash does not compile `parse.y` directly: bison turns the grammar into a C file, `y.tab.c`, and the source ships that file ready-made. `make` regenerates `y.tab.c` only when `parse.y` is newer. When Apple applied the patches, `parse.y` became newer and `y.tab.c` was regenerated; GitHub's tarball gives every file the same time, so `make` sees nothing to do and compiles the old, unpatched parser.

D20 changes no file, only the build environment, rule 2's first choice ([The rules](../method/rules.md#rule-2-the-smallest-fix-in-this-order)). [patches/bash-76.2/touch](https://github.com/nyg/PowerDarwin/blob/master/patches/bash-76.2/touch) lists `bash/parse.y`, and `scripts/stage-sources` touches every file a project's `touch` file lists after unpacking it. bison 2.3 in the build environment then regenerates `y.tab.c`. Built so, `` x=`echo 'a #b'` `` gave `a #b`, and ncurses built.

### `sw_vers` from Darwin 8 (D121)

Leopard's `/usr/bin/sw_vers` comes from a closed project, which no Darwin 9 build list names, and none of the Roots the build uses holds it. For a closed part, rule 2 leaves the feature out or writes a replacement; here Apple once published one.

Apple published an open `sw_vers` in DarwinTools 1, a project of darwinbuild's Darwin 8.0 build list, `8A428`: one C file under its author's BSD licence, which reads `/System/Library/CoreServices/SystemVersion.plist` through CF's private `_CFCopySystemVersionDictionary`. Its tarball is gone from Apple's site; the Wayback Machine keeps it, and so does nyg/PowerDarwin-roots, from which `fetch-sources` takes it first. [D121](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d121) builds it with the dependencies of its 8A428 entry, renamed for Darwin 9's toolchain. Its Makefile also builds `startupfiletool`, a tool to fill an HFS+ volume's startup file that Leopard does not ship, and installs a `SystemVersion.plist` for Darwin 8.0, so the build runs only its `sw_vers` target, and the image keeps the `SystemVersion.plist` that `make-test-image` writes.

### `tar` and the quarantine library (D122)

Without [D122](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d122), gnutar does not link:

```text
Undefined symbols:
  "_qtn_file_apply_to_path", referenced from:
      _apply_qtn_to_path in extract.o
```

Apple's `quarantine.diff` calls the closed quarantine library to mark extracted files (above). The build environment's `quarantine.h`, [D8](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d8)'s do-nothing stubs, has every function of the library that gnutar calls but that one. D122 adds it, so the build environment changes and gnutar's source does not, rule 2's first choice.

### curl's manual (D123)

`curl --manual` prints a manual compiled into the program, from `src/hugehelp.c`, which `make` regenerates from the man page when the page is newer. Apple's `docs__curl.1.diff` changes the page, and when Apple's build applied it the page became newer, so the manual was made again with Apple's change. GitHub's tarball gives every file the same time, so without [D123](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d123) our build compiles the `hugehelp.c` that curl 7.16.3 ships, made from curl's own page, and `curl --manual` prints another manual than Leopard's: the trap of bash's parser (D20, above).

D123 touches the page when the source is staged, as D20 touches bash's grammar, and the manual is made again with the build environment's `nroff`. Like D20, it changes the build environment and no source.

### srm's version (D161)

`srm --version` prints the version that srm's `configure` script compiles in. srm 6's `configure.in` gives `1.2.8/Apple-6`, but the `configure` made from it that the tarball ships was made before Apple raised it and says `1.2.8/Apple-4`. When Apple raised it, `configure.in` became newer, and `make` made `configure` again. GitHub's tarball gives every file the same time, so without [D160](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d160) our `srm` prints `1.2.8/Apple-4` where Leopard's prints `1.2.8/Apple-6`: the trap of bash's parser (D20, above).

D161 touches `configure.in` when the source is staged, then, after it, `aclocal.m4`, the four `Makefile.in` and `config.h.in`, which autoconf and automake made from it too. `make` then makes only `configure` again, with the build environment's autoconf 2.61, and runs it again; the other files would ask for aclocal and automake 1.6, and the build environment has 1.10. Like D20, it changes the build environment and no source.

### tcpdump's libpcap (D151)

Without [D151](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d151), tcpdump's `configure` stops:

```text
checking for main in -lpcap... no
configure: error: see the INSTALL doc for more info
```

tcpdump captures packets through libpcap, and Leopard's links `/usr/lib/libpcap.A.dylib`. Its entry in the build list does not name libpcap, so darwinbuild leaves libpcap out of the BuildRoot. D151 adds libpcap to the entry's build dependencies: the build list changes and the source does not, rule 2's first choice ([The rules](../method/rules.md#rule-2-the-smallest-fix-in-this-order)). libpcap is built from source just before tcpdump, so darwinbuild installs our Root of it, not Apple's archived one, which [rule 5](../method/rules.md#rule-5-open-source-only-in-the-image) keeps off the image.

### Order files for tidy and libxml2 (D153)

Without [D153](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d153), tidy's and libxml2's builds stop when they link their libraries:

```text
ld: can't open order file: /usr/local/lib/OrderFiles/libtidy.order
```

An order file lists the functions of a library in the order the linker should lay them out, so that those used together share pages of memory. Apple makes its own and does not publish them. D153 puts an empty `libtidy.order` and `libxml2.order` into the build environment, as [D70](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d70) does for Kerberos, and the linker keeps the order of the object files. The functions are the same, in another order.

### libxml2 and libxslt for PowerPC alone (D115)

libxml2's Makefile links with `-arch i386 -arch ppc -arch ppc64 -arch x86_64`, whatever the build asks for, and its `configure` stops, as the build environment has no Intel libraries:

```text
ld: could not find entry point "start" (perhaps missing crt1.o) for architecture i386
configure: error: C compiler cannot create executables
```

libxslt's `configure`, as Apple publishes it, names the same four architectures in libtool's link flags, and its install stops at `strip` on the Intel slices. Both Makefiles then thin `xmllint`, `xmlcatalog` and `xsltproc` with `lipo -remove x86_64 -remove ppc64`, which fails when there is no `x86_64` slice to remove. [D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115), which builds every project for PowerPC alone, patches both: the link flags take their architectures from `RC_ARCHS`, and the thinning removes only the slices there are, as D115's patch of ruby does. The libraries keep `ppc` and `ppc64`, and the three programs only `ppc`, as Leopard's have `i386` and `ppc`.

### The smaller ones

- [D4](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d4): file_cmds includes OpenSSL's headers without listing OpenSSL, so the OpenSSL Root goes into the build environment first.
- [D19](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d19): ncurses unpacks a `.tar.bz2` without listing bzip2, so bzip2 is built first.
- [D160](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d160): libxslt's and xar's entries name no dependency, though both link libxml2, so without D160 they build against Apple's archived libxml2 Root that X11libs leaves in the BuildRoot, or with `--without-x11` against none. D160 gives each libxml2 as a build dependency, a change of the build list and not of the source, rule 2's first choice; with it, their programs and libraries are the same as with Apple's Root.
- [D43](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d43): system_cmds is built without `arch`, which is written in Objective-C on the closed Foundation.

## How it is proved

### grep, ps, less, vi, syslogd and ntpd

In QEMU, syslogd started, printed messages on the console and wrote them to `/var/log/system.log`. Over SSH, `grep`, `ps`, `less` and `vi` ran, ntpd set the clock to the right date, and dyld's job built its shared cache once ([libSystem, dyld and CoreFoundation](libsystem.md)).

On the iMac, the same image was restored onto the `Darwin9` partition and chosen in the Startup Manager by holding Option at power-on, with the kernel started with `-v` for a verbose boot. Over SSH from another Mac:

1. `grep`, `ps`, `less` 394 and Vim 7.2 ran.
2. `/var/log/system.log` filled, and dyld built its cache once.
3. ntpd set the clock, and `date` then gave the right time.

How the clock is right from boot is in [The clock, restart and power-off](clock-and-power.md).

### Against Leopard's binaries

The programs of awk, gnutar, gnuzip, file, lsof, top and curl, and those of bzip2, gnudiff, patch_cmds, groff, man, netcat, remote_cmds, cron, bind9, rsync, zip, screen, nano and developer_cmds, were compared with Leopard 10.5.8's, on the build machine, program by program, by the disassembly and the strings of each `ppc` slice ([How testing is done](../method/testing.md#comparing-with-leopards-binaries), [Binaries compared with Leopard's](../reference/binaries.md)). Those of awk, gnutar, gnuzip, file, lsof, top and developer_cmds were also compared with Apple's archived Roots of the same versions; curl has none. All of ours are PowerPC only, where Apple's also carry `i386` ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)).

- `hexdump` and `od`, one program under two names, have the same instructions and strings as Leopard's. developer_cmds' eight other programs have the same instructions and strings as Apple's archived Root of developer_cmds 49; the build machine's, which Xcode installed, are another build, with fewer instructions in six of them.
- `file`, `top`, `gzip` and `curl` have the same instructions and strings as Leopard's, and so does `libcurl.4.dylib`; `curl --manual` prints the same bytes.
- `cmp`, `diff`, `diff3`, `sdiff`, `patch`, `nc`, `rsync`, `screen`, `crontab`, `bzip2` with its library, 33 of remote_cmds' 35 programs, `logger` among them, and 20 of groff's 22 have the same instructions and strings as Leopard's.
- The eight programs of zip, `zip` and `unzip` among them, and `nano` have the same instructions; the strings of six of the eight and of `nano` differ only in the date of the build, and for `nano` its time, which they print with their version.
- `lsof` has the same instructions at other addresses: it writes the build's date, host name and `uname -a` into the binary, and longer strings move its code.
- `man` has the same instructions at other addresses, and the same strings, one of them in another place; its `/etc/man.conf` is the same file as Leopard's.
- `awk` has the same instructions as Apple's 9A581 Root; Leopard's own `awk`, of 10.5.0, calls `strtod` where ours and the Root call `strtod$UNIX2003`. In the same way `cron` calls `daemon$1050` where Leopard's, of 10.5.0, calls `daemon`.
- `tar` imports six functions fewer than Leopard's, the `__qtn_*` functions of the quarantine library, which D8's stubs, with D122's for `qtn_file_apply_to_path`, replace inline.
- `telnet` and `timed` have as many instructions as Leopard's, with the same constants, but in one place each, around a division by a constant, other registers in another order.
- groff's `eqn` and `refer` hold other parsers. Leopard's were made again from their grammars, which Apple did not change, by a bison 2, whose parsers say `memory exhausted`; ours are those that groff 1.19.2 ships, made by another yacc, whose parsers say `yacc stack overflow`. The grammars are older than the parsers in groff's tarball, so `make` keeps the parsers.
- BIND's twelve programs, `dig`, `host`, `nslookup` and `named` among them, are 79 instructions shorter each, with the same strings but for the date of the build in `named` and `lwresd`. Its SHA-1 code, in `lib/isc/sha1.c`, swaps the bytes of each word it reads unless `configure` defines `WORDS_BIGENDIAN`. Ours defines it, as `configure` found a big-endian machine; the `ppc` slice of Leopard's swaps the bytes, so it computes SHA-1 as a little-endian machine would. BIND uses its SHA-1 for TSIG signatures, DNSSEC's DS digests and RSA-SHA1 signatures: for the same key, `dnssec-signzone` wrote a DS record whose SHA-1 digest was `F1A4EA14…` with Leopard's binary and `B0B858C6…` with ours, the digest that Python's `hashlib` computes from the record, and the same SHA-256 digest with both.
- The data files are the same but for two kinds of difference: the compressed manual pages differ in their gzip headers only, and `file`'s compiled `magic.mgc` in byte order only, as Apple compiled Leopard's on an Intel Mac; `file` reads either.

The programs and libraries of bc, misc_cmds, basic_cmds, mail_cmds, lukemftp, libpcap, tcpdump, crontabs, doc_cmds, tcsh, zsh and ksh were compared the same way with Leopard 10.5.8's, and zsh's and ksh's also with Apple's archived Roots of the same versions. Their data files are the same as Leopard's, the compressed manual pages once uncompressed.

- `bc` and `dc`, the five programs of misc_cmds, `cal` among them, the four of basic_cmds, the six of mail_cmds, `ftp`, `libpcap.A.dylib`, `tcpdump`, `newsyslog`, the four of doc_cmds, `makewhatis` among them, and `tcsh`, also installed as `csh`, have the same instructions and strings as Leopard's.
- `zsh` has the same instructions as Leopard's but in one call, to `strtod$UNIX2003`, where Leopard's own, of 10.5.0, calls `strtod`; Apple's 9A581 Root calls `strtod$UNIX2003`, as ours does, as for `awk`. Its strings differ from both in one: `$MACHTYPE`, which zsh's `configure` takes from the machine it runs on, is `powerpc` in ours and `i386` in the `ppc` slices of Leopard's and of the Root. 29 of its 30 modules have the same instructions and strings as Leopard's; the last, `zftp.so`, keeps its empty string at another place among its strings, so four of its functions load it from another address.
- `ksh` has the same instructions as Leopard's, at other addresses, and the same strings but for its host type, given twice: `darwin.ppc` in ours, `darwin.i386` in Leopard's `ppc` slice. AST's build also runs a program, `features/sfinit.c`, that writes a table of the powers of ten of a `long double`, `sf_ldbl_pow10`, up to the largest that the machine running it holds: 10^308 on PowerPC, where a `long double` is two `double`s, so our table has 309 entries. Leopard's has 4,933, up to 10^4932, the largest of an Intel Mac's `long double`, 73,984 bytes more. With the smaller table, ksh's code starts 256 bytes later in its segment, and the addresses it uses move with it.

The programs and libraries of srm, cscope, diffstat, cxxfilt, enscript, uucp, texinfo, tidy, libxml2, libxslt and xar were compared the same way with Leopard 10.5.8's.

- `srm`, `cscope`, `diffstat`, uucp's eleven programs, `cu` and `uucico` among them, `tidy`, `tab2space`, `xmllint`, `xmlcatalog`, `xsltproc`, `libxslt.1.dylib`, `libexslt.0.dylib`, `xar` and `libxar.1.dylib` have the same instructions and strings as Leopard's.
- `libxml2.2.dylib` and `libtidy.A.dylib` have the same number of each instruction as Leopard's and the same strings, with their functions in another order: Apple laid them out by its order files, which D153 leaves empty.
- `info`, `makeinfo` and Texinfo's three other programs, the three of enscript and `c++filt` have the same strings, and more instructions, in the code of gettext that they carry for their messages. gettext's `configure` tests whether dividing an integer by zero stops a program, as on an Intel Mac, where Apple built Leopard, and not on PowerPC; finding it does not, it compiles a test of each divisor before gettext divides, which raises the signal itself. `c++filt` also calls libSystem's `strncmp`, where Leopard's carries libiberty's own, which libiberty's `configure` compiles in when it cannot run its test of the system's, as when building for another architecture than the machine's.

### Real tasks, in QEMU and on the iMac

Two images were tested this way: one with awk, tar, gzip, file, lsof, top and curl, and a release image with every command of this chapter. `check-image` found every file of each in the Roots of the builds, but those that `make-test-image` writes ([Making the image](../method/making-the-image.md#checking-every-file)), and the checks of `make-release` found the release image fit to publish. Each was booted in QEMU, then installed with `install-image` on the iMac and started there, with files served by the current Mac. Each command did the same task on both machines, with the same result:

- `awk` summed a column, counted the regular files of `/usr/bin` and their bytes, and found the account with user ID 0 in `/etc/passwd`;
- `diff -u` made a patch that `patch` applied, after which `cmp` found the two files the same; `diff -r`, `diff3` and `sdiff` compared folders and files;
- `nano` wrote a file of two lines;
- `tar` made, listed and extracted an archive of a folder holding a symbolic link, plain and with `-z`, and every file kept its MD5;
- `file` named Mach-O executables, the two architectures of libSystem one by one, the kernel, text, a shell script, the two archives, and its own big-endian `magic.mgc`. `file -i` prints `regular file`, as on Leopard, whose POSIX patch gives `-i` that meaning; `-I` prints MIME types;
- `gzip -9` and `gunzip` gave back the same MD5, and so did `gzip -c` piped into `zcat`;
- `bzip2 -9`, `bunzip2` and `bzcat` gave back the same bytes;
- `zip -r` packed a folder holding a symbolic link, `zip -T` tested the archive, and `unzip` gave back the same tree; `unzip` also unpacked an archive made by the current Mac's `zip`, with the same MD5s and the link kept;
- `lsof` listed launchd's open files and the TCP sockets, launchd's on ports 22, 139 and 445 among them, and `lsof -t -c sshd` found the same process ID as `ps`;
- `top -l 1` printed the process table, and `top -l 2 -o cpu` sorted it by processor use;
- `screen` started a session that was detached, listed as `Detached`, attached again and ended;
- `crontab` installed a table, launchd started `cron` when it appeared, and the job ran every minute;
- `man ls` showed the page in `less` on a terminal, which searched it and quit, and `man` formatted the pages of `diff`, `screen`, `nano`, `cron`, `zip` and `dig`;
- `curl` downloaded a 300,000-byte file from the current Mac over HTTP with its MD5 unchanged, and pages from the internet over HTTP;
- `rsync -a` copied 686 manual pages, then copied again only the one changed; it copied a folder over SSH to the same machine, with ours at both ends, and the current Mac's `openrsync` sent a folder to it over SSH;
- `nc` listened on a port and received a line from another `nc`, fetched a file from the current Mac's web server, and found port 22 open with `-z`;
- `telnet` fetched the same file and showed sshd's banner on port 22, and a line that `logger` wrote appeared in `/var/log/system.log`;
- `host`, `dig` and `nslookup` resolved names, in QEMU through QEMU's DNS server, and `dnssec-signzone` wrote a DS record whose SHA-1 and SHA-256 digests were those that Python computes.

developer_cmds was tested in QEMU only, on the test image with X11 ([X11](x11.md#in-qemu)). For a file of 24 bytes, text with a NUL and a byte `0xff` among it, `hexdump -C` and `od -c` printed the same lines as the current Mac's, byte for byte. `ctags -x` listed the two functions of a C file, `unifdef -DGREETING` kept only its `#ifdef GREETING` branch, and `indent` rewrote it into a file that gcc compiled and that ran. `rpcgen` turned a protocol of one procedure into a header, a client and a server that gcc compiled, `mkdep` wrote the file's dependencies, and `asa` turned a `1` in the first column into a form feed. `startx` makes its cookie with `hexdump`.

The other shells and the commands of bc, misc_cmds, basic_cmds, mail_cmds, lukemftp, tcpdump, crontabs and doc_cmds were tested in QEMU only, on a test image that `check-image` found built but for `make-test-image`'s own files, with an account made by `configure-image`, and files served by the current Mac over HTTP and FTP:

- `bc -l` computed π from `4*a(1)`, and `bc` 2^100 and 25 factorial exactly; `dc` gave the same 2^100 and printed 255 in hexadecimal;
- `cal 9 1752` printed September 1752 without its eleven missing days, `calendar` picked the two events of 11 and 12 December from a file of three, `units` turned a mile into 1.609344 km and 60 mph into 26.8224 m/s, `tsort` ordered four pairs, and `leave` set its alarm and printed `Time to leave!`;
- `uuencode` and `uudecode` gave back a file of 64 KB of random bytes with its MD5, plain and in base64;
- `from` listed the two messages of a mailbox, `mail -f` printed the second, and `mailx` listed their headers; `mail -s` stopped with `mail: /usr/sbin/sendmail: No such file or directory`;
- `ftp` fetched a 300,000-byte file from an HTTP URL and from an FTP server, by `get` and by an `ftp://` URL, and sent a file back with `put`, every MD5 unchanged;
- `tcpdump` named its versions, tcpdump 3.9.7 and libpcap 0.9.5, listed `en0` and `lo0`, captured the packets of an HTTP connection on `en0` into a file and printed them from it;
- `tcsh` ran a `foreach` loop and `csh` its arithmetic; `zsh` sorted an array, loaded its `mathfunc` and `datetime` modules and ran `compinit`; `ksh`, `Version M 1993-12-28 s+`, filled an associative array, did integer arithmetic and printed with `print -f`; `chsh` made each of the three the account's shell in turn, and SSH logins ran it;
- launchd loaded the four jobs of crontabs, and `periodic daily`, `weekly` and `monthly`, run by hand, each ended with status 0 and wrote its report. The weekly one wrote the database in which `locate` found `libpcap.A.dylib`, and the `whatis` database, in which `apropos crontab` and `whatis tcpdump` found their pages. Its report has a `makewhatis: … No such file or directory` line for each folder of pages, as Leopard's own weekly report has, from the same scripts. The monthly report has `cd: /var/log/fax: No such file or directory`: Leopard's folder for fax logs comes from efax, a project not built;
- `newsyslog -F` turned `/var/log/system.log` over into `system.log.0.bz2`, and syslogd wrote the next line from `logger` into the new file;
- `checknr` found the unmatched font changes in `bc`'s page, and `colcrt` laid out `ls`'s page;
- `comsat`'s job stayed off.

The commands of srm, cscope, diffstat, cxxfilt, enscript, uucp, texinfo, tidy, libxml2, libxslt and xar were tested in QEMU only, on a test image that `check-image` found built but for `make-test-image`'s own files:

- `srm` overwrote and removed a file of 100,000 random bytes;
- `cscope` built its database of two C files, found the two callers of a function and its definition;
- `diffstat` summed up a patch made by `diff -u`, and `c++filt` turned two C++ symbol names back into declarations;
- `enscript` wrote `/etc/hosts` as PostScript;
- `makeinfo` turned a Texinfo file into an Info file, whose chapter `info` printed;
- `tidy` turned a page of HTML with unclosed tags into XHTML;
- `xmllint` laid out an XML file and found the mismatched tags of another, and `xsltproc` applied a stylesheet to the first;
- `xar` packed a folder holding a subfolder, listed it and extracted it, and every file kept its MD5;
- `uuname`, `uucp`, `cu` and `uustat` named the machine and their version, Taylor UUCP 1.07.

Nothing from the commands appeared in the system log: on the iMac with either image, and in QEMU with the release image. With the image of the seven tools, the iMac's log held only the lines that a clean boot leaves ([launchd, startup and the system log](startup.md#what-is-left-in-the-system-log)), sshd answered 87 seconds after the restart, and our `bless` then made Leopard the startup disk again.

### `sw_vers`

The image's `sw_vers` is `ppc7400` and links the libraries Leopard's does, CoreFoundation, `libgcc_s.1` and `libSystem.B`, and reads the version files through the same CF functions and keys. It imports `CFRetain`, `CFRelease`, `CFStringCreateWithFormat` and `fprintf` more, and `fwrite` and `printf` less, since Leopard's comes from another source. Run side by side on Leopard, the two printed the same bytes for `-productName`, `-productVersion` and `-buildVersion`; with no option, Leopard's separates names from values with a tab, and this one with spaces.

On an image made with it, `check-image` found `/usr/bin/sw_vers` identical to its Root's. Booted in QEMU, it printed:

```text
ProductName:    Darwin
ProductVersion: 9.8
BuildVersion:   9L30
```

and `Darwin`, `9.8` and `9L30` for the three options, the values of the image's `SystemVersion.plist`, which launchctl also gave the kernel as `kern.osversion` `9L30`. Installed with `install-image` on the iMac and started there, it printed the same.

### HTTPS

In QEMU and on the iMac, against a server on the current Mac that accepts TLS 1.0:

- with the server's test certificate authority given by `--cacert`, curl checked the certificate (`SSL certificate verify ok`), used AES256-SHA, and the file kept its MD5;
- without `--cacert`, it stopped with `SSL certificate problem` (exit 60), as the bundle does not hold the test authority, and with `-k` it went on unchecked;
- a server certificate signed with SHA-256 stopped it with `ASN1_verify:unknown message digest algorithm`, and `-k` let it through.

Current sites refuse the handshake: example.com with `sslv3 alert handshake failure`, apple.com, github.com and web.archive.org with `tlsv1 alert protocol version`, all exit 35. Leopard's own `curl` on the build machine fails the same way on the same sites.

## What is missing

- Other commands of Leopard's, such as `dscl`, `codesign` and `emacs`, whose projects are not built ([What does not work yet](../synthesis/not-yet.md)).
- HTTPS to current sites, which need TLS 1.2 ([HTTPS](#https)).
- `arch`, which needs the closed Foundation ([D43](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d43)).
- Quarantine marks: `tar` marks no file it extracts, as the quarantine library is closed ([D122](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d122)).

## Where to look

- DEVIATIONS.md: [D153](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d153), [D160](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d160), [D4](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d4), [D19](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d19), [D20](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d20), [D43](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d43), [D121](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d121) to [D123](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d123), [D151](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d151), [D161](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d161); [D8](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d8), [D98](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d98) and [D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115), which they build on.
- [patches/libxml2-17.7.8/](https://github.com/nyg/PowerDarwin/blob/master/patches/libxml2-17.7.8/) and [patches/libxslt-8.4.3/](https://github.com/nyg/PowerDarwin/blob/master/patches/libxslt-8.4.3/), D115's patches; [patches/bash-76.2/touch](https://github.com/nyg/PowerDarwin/blob/master/patches/bash-76.2/touch), curl-42's [touch](https://github.com/nyg/PowerDarwin/blob/master/patches/curl-42/touch) list, srm-6's [touch](https://github.com/nyg/PowerDarwin/blob/master/patches/srm-6/touch) list, [patches/system_cmds-433.8/](https://github.com/nyg/PowerDarwin/blob/master/patches/system_cmds-433.8/), [env/quarantine.h](https://github.com/nyg/PowerDarwin/blob/master/env/quarantine.h).
- [scripts/stage-sources](https://github.com/nyg/PowerDarwin/blob/master/scripts/stage-sources), which touches the files of each `touch` list; [scripts/prepare-buildroot](https://github.com/nyg/PowerDarwin/blob/master/scripts/prepare-buildroot): `step_D153`; [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image): `ntp.conf` and `SystemVersion.plist`; [scripts/check-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/check-image).
- [manifest/9L30.tsv](https://github.com/nyg/PowerDarwin/blob/master/manifest/9L30.tsv), for the projects' versions; [manifest/plists/9A581.plist](https://github.com/nyg/PowerDarwin/blob/master/manifest/plists/9A581.plist): the entries of DarwinTools, top, curl, tcpdump, libxslt and xar, all but the first naming fewer dependencies than they use.
- In bash-76.2: `patches/bash32-001`. In ncurses-21: `MKhashsize.sh`. In ntp-37.3: `ntpd-wrapper`.
