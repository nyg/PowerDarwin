# Samba

## What you will learn

- What Apple's Samba 3.0.25b needs to build without Apple's closed frameworks.
- Which settings of `/etc/smb.conf` let today's Mac client log in with a password that `smbpasswd` sets.
- How launchd starts smbd at the first connection, and why smbd stops a minute after boot when Samba's preference job runs.
- How file sharing is proved, in a chroot of the image and on an iMac G5 (`PowerMac12,1`).

## What works

On the iMac, the image shares `/Users/Shared` as `Shared` over SMB1. launchd listens on Samba's ports, 139 and 445, from boot, and starts `smbd -F` at the first connection. The current Mac mounts the share as root, and files copied both ways keep their checksums. smbd is Samba 3.0.25b with Apple's changes: `smbd -V` prints `3.0.25b-apple`. QEMU's `mac99` has not served a share.

## How sharing starts

Apple's `smbd.plist` is a launchd job that listens on ports 139 and 445 and starts `smbd -F` on the first connection. Apple ships it disabled; turning on file sharing enables it on Leopard, and `make-test-image` enables it on the image ([Making the image](../method/making-the-image.md#the-files-it-writes)).

Another of Samba's jobs runs `synchronize-preferences` whenever the SMB server's preferences file in `/Library/Preferences/SystemConfiguration` changes, a file that the closed Sharing preference pane writes on Leopard. The image leaves that job out ([D113](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d113), below).

## Its configuration

`make-test-image` writes `/etc/smb.conf` ([D113](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d113)):

```text
[global]
	workgroup = WORKGROUP
	server string = Darwin 9.8
	security = user
	passdb backend = tdbsam
	opendirectory = no
	use spnego = no
	unix password sync = no
	load printers = no
	printcap name = /dev/null
	disable spoolss = yes
	wide links = no

[Shared]
	path = /Users/Shared
	read only = no
```

Three lines matter most:

- `passdb backend = tdbsam` keeps accounts and password hashes in Samba's own file, set with `smbpasswd -a`.
- `opendirectory = no`. Apple's Samba hands passwords to Apple's directory services by default: samba-187.8's `param/loadparm.c` sets `Globals.bOpenDirectory = True`, and with it `pdb_set_plaintext_passwd`, in `passdb/pdb_get_set.c`, computes no NT hash, so `smbpasswd -a` would store none and every login would fail.
- `use spnego = no`. SPNEGO is the exchange in which client and server agree how to authenticate. The current Mac's client sends a `mechListMIC` field in it, which Samba 3.0.25b's `spnego_parse_auth` (`libsmb/clispnego.c`) rejects with `spnego_parse_auth failed at 380`. Without SPNEGO, the client logs in.

The `darwin_streams` module, a plug-in of smbd's for Mac clients, uses Apple's closed byte-range locks only with `darwin_streams:brlm = yes`, which this file does not set ([D108](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d108), below).

## How it is built

samba 187.8 is Samba 3.0.25b with Apple's changes. With four deviations, D106 to D109, it built in 25 minutes: `smbd`, `nmbd`, `smbpasswd`, `pdbedit`, `testparm`, `synchronize-preferences`, from its `prefsync` source, and the rest. Like every project, it is built for PowerPC only ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)). `make-test-image` copies its Root onto the image, writes `smb.conf`, enables `smbd.plist` and removes the preference job ([Making the image](../method/making-the-image.md#the-files-it-writes)).

## What differs from Apple's

### Without the ByteRangeLocking framework (D107, D108)

Samba's Makefile links every program with `-framework ByteRangeLocking`, a private, closed framework of Apple's, unless `RC_RELEASE` is `Darwin`. [D107](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d107) sets that, Apple's own switch, as [D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69) does for bootp: a setting of the build environment, rule 2's first choice ([The rules](../method/rules.md#rule-2-the-smallest-fix-in-this-order)). It also gives `smbd` the CoreFoundation and Security links that Apple's build got from CUPS, which the build environment lacks. Without them, configure's link tests stop at `ld: framework not found ByteRangeLocking`, and the link of `bin/smbd` at undefined `_CFRelease` and `_SecKeychainFindGenericPassword`.

The `darwin_streams` module links the framework itself, and its link stops at `ld: framework not found ByteRangeLocking`. The framework is closed, so its feature is left out: [D108](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d108) drops that link. The module calls the framework only with `darwin_streams:brlm = yes`, which the image's `smb.conf` does not set.

### Preferences that only log (D109)

`prefsync`, the source of the `synchronize-preferences` tool, announces changes through `CFNotificationCenter`, which CF-Lite lacks ([libSystem, dyld and CoreFoundation](libsystem.md)):

```text
lib/utils.cpp:135: error: 'CFNotificationCenterRef' was not declared in this scope
```

Only Apple's closed CoreFoundation has it, so the feature is left out: [D109](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d109) makes it only log them.

### Stopped a minute after boot (D113)

```mermaid
sequenceDiagram
    participant C as current Mac
    participant L as launchd
    participant P as synchronize-preferences
    participant S as smbd
    Note over L: with the preference job
    L->>L: listens on ports 139 and 445
    L->>P: the SMB preferences file appeared
    P->>L: file sharing off: unload smbd
    C->>L: Connection refused
    Note over L: without it (D113)
    L->>L: listens on ports 139 and 445
    C->>L: connects
    L->>S: starts smbd -F
    C->>S: mounts Shared, copies files
```

With the preference job on the image, the ports close a minute after boot. The SMB server's preferences file appears at the first boot holding only the NetBIOS name and code page, so `synchronize-preferences` finds file sharing off, unloads smbd and writes `Disabled` back into `smbd.plist`. Connections are then refused.

On Leopard, the closed Sharing pane writes that file. [D113](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d113) leaves that feature out: it removes the preference job from the image, and sets sharing in `smb.conf` and `smbd.plist` instead (above).

### The smaller ones

- [D106](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d106): the build list gives samba neither CoreFoundation nor Security, which its code includes, and `manifest/plists/9A581.plist` adds both.

## How it is proved

### In a chroot of the image

Samba's `testparm` is one of the 25 checks that ran in a chroot of the image on the build machine and on the iMac, and it passed in both ([Compilers, Perl, Python and Ruby](compilers-and-languages.md#how-it-is-proved)).

In the chroot, smbd, started after `smbpasswd -a root` with a test password, shared `/Users/Shared`. The current Mac mounted it over SMB1, and a 15-byte file copied one way and a 24-byte and an 8 MB file copied the other kept their checksums.

A chroot cannot show launchd starting smbd, since it reaches the build machine's own launchd, nor our kernel or the real partition ([How testing is done](../method/testing.md#a-chroot-on-the-build-machine)).

### On the iMac

The image was restored onto `Darwin9` and made the startup disk from Leopard with `bless` ([Booting](booting.md)). The same partition was then booted twice:

- With the preference job: sshd answered 76 seconds after the restart, and smbd was unloaded a minute after boot (above). With the preference job removed and smbd loaded again, the current Mac mounted the share through launchd's smbd.
- Without the preference job: launchd listened on ports 139 and 445 from boot and started `smbd -F` at the first connection. The current Mac mounted `Shared` as root with the test password, and a 32 MB file copied to the iMac and another copied from it kept their checksums. `smbd -V` printed `3.0.25b-apple`. Our `bless` then made Leopard the startup disk again.

The image of the tests in the chroot and on the iMac predates [D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115): its Samba also carried `i386` slices, as Apple's does.

In the tests of the everyday commands, `lsof` found launchd's sockets on ports 139 and 445, in QEMU and on the iMac ([Everyday commands](commands.md#real-tasks-in-qemu-and-on-the-imac)).

## What is missing

- SPNEGO, which `smb.conf` turns off for today's Mac client ([D113](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d113)).
- The byte-range locks of `darwin_streams` ([D108](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d108)).
- File sharing set from a preference pane: sharing is set in `smb.conf` and `smbd.plist` ([D113](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d113)).
- Any later version of the protocol: Samba 3.0.25b speaks SMB1 only.
- A test in QEMU: Samba was proved in a chroot and on the iMac only.

## Where to look

- DEVIATIONS.md: [D106](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d106) to [D109](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d109) and [D113](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d113); [D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69) and [D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115).
- [patches/samba-187.8/](https://github.com/nyg/PowerDarwin/blob/master/patches/samba-187.8/).
- [manifest/plists/9A581.plist](https://github.com/nyg/PowerDarwin/blob/master/manifest/plists/9A581.plist): samba's entry.
- [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image): `smb.conf` and `smbd.plist`.
- In samba-187.8: `samba/source/param/loadparm.c`, `passdb/pdb_get_set.c` and `libsmb/clispnego.c`.
