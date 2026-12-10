# Logins, accounts and passwords

## What you will learn

- How a console login goes from getty through `login` and PAM to a shell, and which PAM module checks the password.
- Where accounts live: in DirectoryService's local directory, or in `/etc/master.passwd` when DirectoryService is not running.
- How `passwd` keeps a password as a shadow hash, why `pam_securityserver` comes before `pam_unix`, and how the administrator account runs commands as root with `sudo`.
- How OpenDirectory is built without the closed parts it includes, and why pam_modules and system_cmds are built twice.
- Which projects DirectoryService pulls in, Kerberos, Cyrus SASL, LDAP.framework, the password server, SQLite and tcl, and how their builds differ from Apple's.

## What works

On QEMU's `mac99` and on an iMac G5 (`PowerMac12,1`), root logs in on the console and over SSH. getty prints `login:`, `login` hands the password to PAM, and PAM checks it with `pam_securityserver`, which asks securityd, which asks DirectoryService; `pam_unix` stands behind it for an account that still has a `crypt()` hash. launchd starts DirectoryService on demand, and Libinfo reads accounts and groups from its local directory. `passwd` changes a password, which DirectoryService keeps as a shadow hash, and `chsh` changes a login shell, as tested in QEMU. A new image has no account to log in with: `install-image`, or `configure-image` on an image for QEMU, makes an administrator account, which runs commands as root with `sudo`, while root keeps no password; a test image gives root a test password ([Making the image](../method/making-the-image.md#accounts)).

## A console login

launchd starts getty on the console from its job `com.apple.getty` ([launchd, startup and the system log](startup.md#jobs-and-the-consoles-getty)). getty opens the console, prints a banner and `login:`, reads a name, and runs `login` with it. login asks for the password and hands both to PAM, the pluggable authentication modules: a library that reads a policy file per service, here `/etc/pam.d/login`, and calls the modules it lists in four phases. Apple's file for `login`, in pam 32.1, has these lines for the `auth` and `session` phases; the `account` phase calls `pam_permit` and the `password` phase `pam_deny`:

```text
auth       required       pam_nologin.so
auth       sufficient     pam_securityserver.so
auth       sufficient     pam_unix.so
auth       required       pam_deny.so
session    required       pam_launchd.so
session    required       pam_uwtmp.so
```

The image has Apple's file. `sufficient` means that if the module succeeds, the phase succeeds; if it fails, PAM goes on to the next line. Linux-PAM keeps a module it cannot load as a "faulty module" whose calls fail, so a `sufficient` line for a missing module only sends PAM on to the next one.

`pam_securityserver` asks securityd to check the password, and securityd asks DirectoryService ([Security and login sessions](security.md)). pam_unix checks the password the classic way: it asks Libinfo for the user's record with `getpwnam`, and compares the stored hash with `crypt()` of what was typed. Libinfo, part of libSystem, asks DirectoryService for records; when DirectoryService is not running, it reads `/etc/master.passwd` and `/etc/group` itself.

```mermaid
sequenceDiagram
    participant G as getty
    participant L as login
    participant P as PAM
    participant S as securityd
    participant I as Libinfo
    participant D as DirectoryService
    G->>G: prints login:, reads "root"
    G->>L: runs login root
    L->>P: auth phase
    P->>S: pam_securityserver: checks the password
    S->>D: against root's record
    P->>I: if that fails, pam_unix: getpwnam("root")
    I->>D: reads root's record
    P->>P: crypt() of the password matches
    L->>P: account phase: pam_permit
    L->>P: session phase: pam_launchd, pam_uwtmp
    L->>I: initgroups("root")
    L->>L: becomes root, runs -sh
```

pam_uwtmp records the login, so that `who` lists it. pam_launchd moves the login into the security session that launchd made for getty ([Security and login sessions](security.md)).

## Accounts in DirectoryService

On Leopard, accounts and groups do not live in `/etc/master.passwd`. They live in directories served by DirectoryService: the local directory on the machine, and network directories such as LDAP servers or Active Directory. The local directory is a folder of property lists, one per record, under `/var/db/dslocal/nodes/Default`; root's is `users/root.plist`. launchd starts DirectoryService on demand. When it runs, Libinfo asks it for every user and group, so `getpwnam` in a login reads root's record from there.

DirectoryService's daemon is built with all its plug-ins, and they bring in a whole stack of other projects: OpenLDAP's LDAP.framework for its LDAP plug-in, Cyrus SASL, whose headers it includes, the password server's own framework, SQLite for the local directory's plug-in, and, under LDAP and SASL, Kerberos. Kerberos is a network login protocol built on tickets; Cyrus SASL is a library through which a protocol such as LDAP chooses a login method; LDAP is the protocol of network directories; the password server is Mac OS X Server's store of passwords. So the projects that a single local login needs are many more than it uses.

## Passwords and shadow hashes

`passwd` changes a password through DirectoryService, which then keeps the account's password as a shadow hash in `/var/db/shadow/hash` and leaves `********` where the `crypt()` hash was. `pam_unix` cannot check that; `pam_securityserver` can, as it asks securityd, which asks DirectoryService. So `pam.d/login`, `pam.d/sshd` and `pam.d/su` list it first, as Apple ships them ([D84](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d84), a dropped row, is in [Kinds of deviation](../synthesis/kinds-of-deviation.md)), and `pam_unix` stays behind it for an account that still has a `crypt()` hash, such as root's in a test image ([Making the image](../method/making-the-image.md#roots-password)).

## The administrator and sudo

Root has no password on a new image, as on Leopard, where Setup Assistant makes the first account and root stays disabled. `configure-image`, which `install-image` runs, makes that account before the first boot: a record in the local directory, in the groups `staff` and `admin`, with a shadow hash of its password, and a home folder in `/Users` ([Making the image](../method/making-the-image.md#setting-it-up)). `sudo` 1.6.8p12, from Apple's sudo 28, runs a command as root for a user whom `/etc/sudoers` allows, once that user has typed their own password. Apple's file, which the image has as it is, ends with two rules:

```text
root	ALL=(ALL) ALL
%admin	ALL=(ALL) ALL
```

`%admin` names the group. sudo, built by Apple with `-D__APPLE_MEMBERD__`, asks DirectoryService whether the user is in it through `mbr_check_membership`, and checks the password with PAM's `sudo` policy, which lists `pam_securityserver` first, as `login` does. sudo keeps its timestamps in `/var/db/sudo`.

## OpenDirectory

OpenDirectory is the interface to directory services that Leopard introduced: accounts, groups and their passwords, wherever they are stored. Its framework has an outer Objective-C part and, inside it, a C part, CFOpenDirectory, on which `passwd`, `chpass` and `pam_securityserver` all build. Apple's `passwd`, `chpass`, `pam_securityserver` and `bootpd`, the DHCP and NetBoot server of [Ethernet, DHCP and SSH](network.md), link `OpenDirectory.framework` only for the C functions it re-exports from CFOpenDirectory, and import none of its classes.

CFOpenDirectory links DirectoryService, and includes a private header of Apple's closed CoreFoundation; the outer part needs the closed Foundation. So the image's OpenDirectory is CFOpenDirectory, built with a stand-in for that header, and a framework that re-exports it without the Objective-C part ([D126](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d126), [D127](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d127), below).

## How it is built

Five projects make the console login:

- `files`: the volume's folder hierarchy, the `/etc`, `/tmp` and `/var` links, and the files of `/etc`, among them `ttys`, `gettytab`, `master.passwd` and `group`. Without it the image has no accounts at all, and bash's prompt reads `I have no name!`.
- `pam`: Linux-PAM as Apple ships it, `libpam` and its helper libraries, six modules and the `pam.d` files.
- `pam_modules`: Apple's own modules, `pam_unix`, `pam_uwtmp`, `pam_afpmount`, `pam_launchd`, `pam_sacl` and `pam_securityserver`.
- `system_cmds`: `getty`, `login`, `passwd`, `chpass`, `reboot`, `halt`, `shutdown`, `sysctl`, `dmesg`, `dynamic_pager` and the rest.
- `text_cmds`: `cat`, `ed`, `head`, `tail`, `sed`, `sort`, `wc` and 28 others.

sudo 28 comes after them, with its build list's dependencies, pam and bsm among them, unchanged.

make-test-image copies their Roots into the image and installs the getty job ([Making the image](../method/making-the-image.md)).

The directory stack is Kerberos, tcl, SQLite, Cyrus SASL from passwordserver_sasl and passwordserver_saslkerberos, PasswordServer.framework from DSPasswordServerFramework, LDAP.framework from LDAPFramework, then DirectoryService 514.25 and its daemon. `/usr/sbin/DirectoryService` imports 857 of the 864 symbols of Leopard's, also 514.25, and none other; the seven it lacks are D79's and D77's (below). LDAPFramework, Kerberos and passwordserver_saslkerberos are built in an order that D74 explains.

CFOpenDirectory and OpenDirectory come at the end of [manifest/build-order](https://github.com/nyg/PowerDarwin/blob/master/manifest/build-order), after DirectoryService, and system_cmds and pam_modules are built a second time after them (D42 and D44, below). Those second builds, with `passwd`, `chpass` and `pam_securityserver`, are the ones on the image. Each of the three imports exactly the symbols that Apple's does.

## What differs from Apple's

### pam_modules and system_cmds, built twice (D42, D44)

Without CFOpenDirectory in the build environment, pam_modules stops in `pam_securityserver`:

```text
OpenDirectory.h:27:51: error: CFOpenDirectory/CFOpenDirectoryConsts.h: No such file or directory
```

and system_cmds in `passwd`'s `od_passwd.c`:

```text
od_passwd.c:127: error: 'ODSessionRef' undeclared
```

CFOpenDirectory needs DirectoryService, which the build order reaches long after system_cmds and pam_modules, which most projects need. [D42](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d42) builds `pam_securityserver` only when CFOpenDirectory is in the build environment, and [D44](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d44) builds `passwd` and `chpass` only then. So the first builds of the two projects leave those three out, and the second builds, after OpenDirectory, have them. Both rows are `deferred`: they change only the first builds, which the image does not use.

### A stand-in for a closed header (D126)

CFOpenDirectory's source is published, but its build stops at once:

```text
CFOpenDirectory.c:39:43: error: CoreFoundation/CFBridgingPriv.h: No such file or directory
```

`CFBridgingPriv.h` is a private header of Apple's closed CoreFoundation, about passing objects between CoreFoundation and Objective-C. The open CF-Lite does not have it, and darwinbuild's archived binary Roots of CFOpenDirectory and OpenDirectory hold only the outer framework. So one closed header closes off everything that uses OpenDirectory.

CFOpenDirectory needs little of it. CFOpenDirectory.c uses four of its macros, `CF_IS_OBJC`, `CF_OBJC_CALL`, `CF_OBJC_VOIDCALL` and `CF_OBJC_FUNCDISPATCH`, which test whether an object is one of Foundation's and hand the call to it, and one function, `_CFRuntimeBridgeClasses`, which ties each of its five types, such as `ODSessionRef`, to an Objective-C class. CF-Lite's own private `CFInternal.h` gives the same macros, under numbered names, the forms they take in a CoreFoundation without Objective-C: `CF_IS_OBJC` is false, and the others do nothing; and CF-476.19 exports `_CFRuntimeBridgeClasses` as a function that does nothing.

No open CoreFoundation, later ones included, holds `CFBridgingPriv.h` itself, so there is no Apple fix to take. [D126](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d126) writes one with those forms, under the names CFOpenDirectory uses, into the build environment, rule 2's first choice ([The rules](../method/rules.md#rule-2-the-smallest-fix-in-this-order)). With no Foundation on the image, every object is a CF object, as the stand-in assumes. CFOpenDirectory then compiles; it exports the same 74 symbols as Apple's, and imports the same but five, which only those macros used: the Objective-C runtime's `objc_msgSend` and `sel_registerName`, CoreFoundation's class tables `__CFRuntimeObjCClassTable` and `__CFRuntimeClassTableSize`, and its garbage-collection flag `kCFUseCollectableAllocator`.

### OpenDirectory without Foundation (D127, D128)

The outer framework is one Objective-C file, `NSOpenDirectory.m`, the classes `ODSession`, `ODNode`, `ODRecord`, `ODQuery` and `ODContext` on top of CFOpenDirectory, and it stops on Foundation:

```text
NSOpenDirectory.h:34:34: error: Foundation/Foundation.h: No such file or directory
```

Foundation is closed, and the programs that link the framework import none of its classes. So [D127](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d127) builds the framework without that file, its header and Foundation: it keeps its C headers and re-exports CFOpenDirectory, as Apple's does, and has no code of its own. CFOpenDirectory and the framework are both built for `ppc` alone, since CFOpenDirectory links DirectoryService, which the build list builds for `ppc` alone ([D128](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d128)).

### A pointer passed where its target was meant (D46)

When DirectoryService is not running, `id -G` and `groups`, which list the user's groups, die without D46:

```text
Bus error
```

Both call Libinfo's `getgrouplist_2`, which returns a newly allocated list of group IDs through a pointer to the caller's pointer. With DirectoryService running, it asks DirectoryService. Without it, it takes another path, in `lookup.subproj/lu_group.c` of Libinfo 278.0.3:

```c
*gid_list = (gid_t *)calloc(gid_count, sizeof(gid_t));
if (*gid_list == NULL) return -1;

status = _old_getgrouplist(name, basegid, (int *)gid_list, (int *)&gid_count);
```

It allocates the list and stores its address in `*gid_list`, then passes `gid_list`, the address of the caller's own pointer, instead of `*gid_list`, the list it has just allocated. `_old_getgrouplist` writes the group IDs there: the first, root's group 0, over the caller's pointer, and the rest over whatever follows it in the caller's memory. The caller then reads its list through a pointer that is now 0. Darwin keeps the first page of every program's memory inaccessible, so that read is a protection fault, which it reports as a bus error.

On Leopard, DirectoryService always runs, so this path is not taken there. `getgrouplist`, which `login` uses through `initgroups`, has no such bug, so login itself works. Libinfo 330, in Mac OS X 10.6, replaced this code, so there is no fix to backport. [D46](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d46)'s [patch](https://github.com/nyg/PowerDarwin/blob/master/patches/Libinfo-278.0.3/0001-getgrouplist-2-without-directoryservice.patch) adds one character, `(int *)*gid_list`.

### `ppc64` where the build list gives two architectures (D74)

A fat binary holds the same program built for several processors ([darwinbuild](../method/darwinbuild.md)). Apple's build list builds for `ppc` and `i386` unless an entry says otherwise, but Apple built many of Leopard's libraries for four architectures, `ppc`, `ppc64`, `i386` and `x86_64`, which this project's copy of the list builds for `ppc` and `ppc64` ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)). A project built for several architectures can link only libraries that have every one of its slices, and the linker checks each architecture apart. Built for all four, the directory stack ran into this from several sides at once:

```text
configure: error: "LDAP libraries missing - skipping LDAP database module"
Undefined symbols: "_gss_wrap"
unbind.c:192: error: 'struct ldapoptions' has no member named 'ldo_sasl_secprops'
SASLCode.h:68:23: error: sasl/sasl.h: No such file or directory
```

The first comes from Kerberos built for four architectures: its LDAP database module needs LDAP.framework, and the archived LDAPFramework Root is `ppc` and `i386` only. The second comes from passwordserver_saslkerberos, Cyrus SASL's Kerberos plug-in, linking our Kerberos on `ppc64`, which a two-way Kerberos lacks. The third and fourth come from LDAPFramework and DSPasswordServerFramework, which find no Cyrus SASL headers: they are in passwordserver_saslkerberos' Root, and neither lists it.

So the three projects depend on each other in a ring: Kerberos on LDAP, LDAP on SASL's headers, SASL's Kerberos plug-in on Kerberos. Apple's 10.5.8 LDAP.framework and Kerberos.framework both carry `ppc64`. [D74](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d74) builds LDAPFramework and Kerberos with `ppc64` in the build list, and adds passwordserver_saslkerberos to the dependencies of LDAPFramework and DSPasswordServerFramework. Built in that order, LDAP.framework came out four-way, then Kerberos in 26 minutes, then the SASL plug-in and PasswordServer.framework. [D65](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d65) is the same lesson in libSystem: libresolv, built for four architectures, found `_DNSServiceProcessResult` on `ppc64` and `x86_64` only once mDNSResponder's `libdns_sd.a` was built for them too, so the build order builds Libsystem after it ([libSystem, dyld and CoreFoundation](libsystem.md)).

### `CFFileDescriptor` replaced by a thread (D79)

Without D79, DirectoryService's daemon fails on its BSD plug-in:

```text
FlatFileNode.h:103: error: 'CFFileDescriptorRef' has not been declared
```

That plug-in serves the classic files of `/etc`, such as `/etc/hosts`, `/etc/group` and `/etc/services`, as directory records, and caches them. To notice when one changes, it watches them with a kqueue, the BSD kernel's event queue. Apple's code hands the kqueue to CoreFoundation as a `CFFileDescriptor`, a run-loop source that calls a function whenever the descriptor is readable, and adds it to the daemon's main run loop. `CFFileDescriptor` is in Leopard's closed CoreFoundation only: CF-Lite has never had it, nor has swift-corelibs-foundation, so there is nothing to backport or borrow.

The kqueue itself is plain BSD, so [D79](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d79)'s [patch](https://github.com/nyg/PowerDarwin/blob/master/patches/DirectoryService-514.25/0005-flat-files-watched-without-cffiledescriptor.patch) drops the run loop and waits on it directly. Where Apple's node creates the `CFFileDescriptor`, ours starts a detached thread:

```c
pthread_create( &watchThread, &attributes, FileChangeThread, (void *) (intptr_t) fKqueue );
```

and the callback becomes `FileChangeThread`, which loops forever on `kevent()` and, for each changed file, does what the callback did: it empties the cache of that file's record type, and for users and groups the membership cache too. Our daemon imports four fewer `CFFileDescriptor` calls than Apple's, and `kCFAllocatorSystemDefault`, which only those used. The other two of the seven missing imports, `CFNotificationCenterGetDistributedCenter` and `CFNotificationCenterPostNotificationWithOptions`, are the calls of `XSEventPortCreate` and `XSEventPortPostEvent`, from the closed `libXSEventPort.a` that [D77](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d77) takes out of the link.

### Smaller differences

- [D41](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d41): pam_modules is built without `pam_serialnumber`, which reads the machine's serial number through the closed AppleSystemInfo framework, and which only Mac OS X Server's PAM files use.
- [D53](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d53): DirectoryServiceMIG copies its MIG headers from the per-architecture folder the build machine's Xcode writes; backported from DirectoryService-621.
- [D64](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d64): a script step of Kerberos is written in Python, so the build machine's Python goes into the build environment, as a build tool only.
- [D67](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d67): Kerberos includes the umbrella headers of the closed CoreServices and ApplicationServices for a few types; small stand-in headers that include CoreFoundation and CarbonCore's headers take their place, as headers only.
- [D68](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d68): Kerberos is built without its login dialog agent and ticket viewer, both Cocoa applications.
- [D70](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d70): Kerberos links with Apple's internal order file, which is not published; an empty one keeps the linker's default order of functions.
- [D71](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d71): SQLite's install expects its Tcl binding, so tcl, built without Tk, becomes its dependency.
- [D72](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d72): Cyrus SASL is built without its MySQL plug-in, which Apple installs disabled.
- [D73](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d73): PasswordServer.framework uses CarbonCore's byte-order macros, so four CarbonHeaders 18.1 headers go into the build environment.
- [D75](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d75): DirectoryService's two DTrace lock probes become empty macros, like Libc's ([libSystem, dyld and CoreFoundation](libsystem.md)).
- [D76](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d76): DirectoryService's framework is built without the Objective-C helper library for plug-ins written on the closed Foundation.
- [D77](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d77): the daemon is built without XSEventPort, a closed Mac OS X Server library, using the switch its source already has.
- [D78](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d78): darwinbuild's copy of Xcode misplaced `APPLE_INTERNAL_DEVELOPER_DIR`, where the daemon looks for SASL's headers; the build list sets it.
- [D96](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d96): the daemon includes or links CF, ICU, IOKit, Security, SQLite and Cyrus SASL, none of which the build list names, so their projects become its dependencies.
- [D144](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d144): `pam_uwtmp` returns `PAM_IGNORE`, and records nothing, when the program that opens the session has set no tty, as pam_modules 126 does; Leopard's copies the missing tty and crashes. xdm sets none for a display that asks for a login over XDMCP ([X11](x11.md)).

## How it is proved

### In QEMU

On an image without DirectoryService, booted in QEMU with `-v`, getty printed `Darwin/BSD (localhost) (console)` and `login:`, and root logged in: Libinfo read `/etc/master.passwd`, pam_unix checked the password, and pam_uwtmp recorded the login, which `who` listed. With D46, `id -G` and `groups` listed root's 11 groups. Libsystem, built again with the patched Libinfo, differed in its `ppc` code from the build before only in that call.

With the directory stack on the image, launchd started DirectoryService on demand, root logged in on the console through it, and `id` listed root's groups from the local directory.

With D126 to D128, CFOpenDirectory and OpenDirectory were built at the end of the build order, then system_cmds and pam_modules again, and an image made with `make-test-image --release` was started in QEMU. Root was given a password as a DES hash, and SSH took it. `passwd`, run over SSH, asked twice for a new one, and DirectoryService then held it as a shadow hash: root's record had `;ShadowHash;` as its `authentication_authority` and `********` as its `passwd`, and `/var/db/shadow/hash` a file named after root's GUID. The old password was refused on the console and over SSH, and so were the new one's first 8 characters; the new one was accepted, on the console and over SSH, before and after a restart, which asked for nothing. `chsh -s /bin/bash root` changed root's shell in the local directory, the next SSH login started bash, and `chsh -s /bin/sh root` put it back.

### On the iMac

The image without DirectoryService, started from Open Firmware with `setenv boot-args -v` and `boot sata/k2-sata@0/@0:4,\\:tbxi`, printed `Darwin/BSD (localhost) (console)` and `login:`, and root logged in to `-sh` in `/var/root`.

An image of the builds with D126 to D128 was installed with an `install-image` that set root's password as a shadow hash. `passwd`, run over SSH, changed it; then, before and after a restart, the old password and the new one's first 8 characters were refused over SSH and by `login`, run in an SSH terminal, and the new one was accepted, while securityd logged `checkpw() succeeded` and `Succeeded authorizing right system.login.tty` for each login. Inside an SSH session `login` then stops at its session phase, as `pam_launchd` makes a new session only from getty; the iMac's own console was not tried with that password.

## What is missing

- OpenDirectory's Objective-C classes, `ODSession`, `ODNode`, `ODRecord`, `ODQuery` and `ODContext`, which need the closed Foundation ([D127](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d127)).
- `pam_serialnumber`, which needs the closed AppleSystemInfo framework ([D41](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d41)).
- Kerberos' login dialog agent and ticket viewer ([D68](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d68)), Cyrus SASL's MySQL plug-in ([D72](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d72)), DirectoryService's helper library for plug-ins written on Foundation ([D76](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d76)), and XSEventPort ([D77](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d77)).
- A password changed by `passwd` has not been tried on the iMac's own console; `login` run inside an SSH session stops at its session phase.

## Where to look

- DEVIATIONS.md: [D41](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d41), [D42](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d42), [D44](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d44), [D46](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d46), [D53](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d53), [D64](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d64), [D65](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d65), [D67](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d67), [D68](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d68), [D70](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d70) to [D79](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d79), [D96](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d96), [D126](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d126) to [D128](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d128), [D144](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d144), and [D84](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d84), dropped.
- [patches/pam_modules-36.2/](https://github.com/nyg/PowerDarwin/blob/master/patches/pam_modules-36.2/), [patches/system_cmds-433.8/](https://github.com/nyg/PowerDarwin/blob/master/patches/system_cmds-433.8/), [patches/Libinfo-278.0.3/](https://github.com/nyg/PowerDarwin/blob/master/patches/Libinfo-278.0.3/), [patches/OpenDirectory-39/](https://github.com/nyg/PowerDarwin/blob/master/patches/OpenDirectory-39/), [patches/DirectoryService-514.25/](https://github.com/nyg/PowerDarwin/blob/master/patches/DirectoryService-514.25/), [patches/Kerberos-75.10.11/](https://github.com/nyg/PowerDarwin/blob/master/patches/Kerberos-75.10.11/), [patches/passwordserver_sasl-118.1/](https://github.com/nyg/PowerDarwin/blob/master/patches/passwordserver_sasl-118.1/).
- [env/CFBridgingPriv.h](https://github.com/nyg/PowerDarwin/blob/master/env/CFBridgingPriv.h), D126's stand-in; [env/CoreServices/](https://github.com/nyg/PowerDarwin/blob/master/env/CoreServices/) and [env/ApplicationServices/](https://github.com/nyg/PowerDarwin/blob/master/env/ApplicationServices/), D67's.
- [manifest/build-order](https://github.com/nyg/PowerDarwin/blob/master/manifest/build-order) and [manifest/plists/9A581.plist](https://github.com/nyg/PowerDarwin/blob/master/manifest/plists/9A581.plist).
- [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image): the getty job, the test password's hash and `root.plist`. [scripts/configure-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/configure-image): the administrator account.
- In system_cmds-433.8: `getty.tproj/com.apple.getty.plist`, `login.tproj/login.c`. In sudo-28: `Makefile`, `sudo/sudoers`, `patches/patch-sudoers` and `patches/DVG-4130827_memberd_group_resolution.patch`. In pam-32.1: `pam.d/login`, `pam/libpam/pam_handlers.c`. In Libinfo-278.0.3: `lookup.subproj/lu_group.c`. In DirectoryService-514.25: `PlugIns/BSD/FlatFileNode.cpp`.
