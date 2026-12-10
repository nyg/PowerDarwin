# Ethernet, DHCP and SSH

## What you will learn

- How the Ethernet port becomes `en0`: AppleGMACEthernet, IONetworkingFamily and configd's InterfaceNamer.
- What configd's dynamic store holds, and how its plug-ins and IPConfiguration fill it with an address, a route and name servers.
- What notifyd does, and which daemons need configd and notifyd.
- How an SSH connection reaches sshd through launchd and launchproxy, and which checks the login passes.
- Which projects make the network, and how their builds differ from Apple's.

## What works

On QEMU's `mac99` and on an iMac G5 (`PowerMac12,1`), AppleGMACEthernet drives the Ethernet port, configd names it `en0`, and IPConfiguration gets an address, a router and name servers by DHCP. `ifconfig`, `netstat`, `ping` and name lookups work. configd answers `scutil`, and notifyd answers `notifyutil`. launchd listens on port 22 and starts sshd for each connection, and root logs in over SSH.

## configd and notifyd

### configd and the dynamic store

configd, the System Configuration daemon, holds the machine's current network state in the dynamic store: a table of keys such as `State:/Network/Global/IPv4`, each holding a property list. Its plug-ins, loaded at start, fill the store: InterfaceNamer names network interfaces, KernelEventMonitor follows the kernel's events, PreferencesMonitor copies the saved network preferences in, IPMonitor picks the primary interface and writes the name servers. Programs read the store and ask to be told when keys change; `scutil` is its command-line client. In configd 212.2, the plug-ins' bundles hold only their `Info.plist`, and their code is linked into configd itself.

configd stays up only with a CF built with [D62](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d62), which [libSystem, dyld and CoreFoundation](libsystem.md) explains.

### notifyd

notifyd is the server behind `notify(3)`: programs post named notifications, such as `com.apple.system.timezone`, and others watch for them, cheaply. diskarbitrationd, which mounts disks as they appear ([Disks, CDs and file systems](disks.md)), registers with configd and notifyd when it starts, and exits without them.

## An interface and its address

The iMac's Ethernet port is Apple's GMAC controller, and QEMU's `sungem` device, which [boot-qemu](https://github.com/nyg/PowerDarwin/blob/master/scripts/boot-qemu) gives the guest, is a model of it. Its driver is AppleGMACEthernet, a plug-in of IONetworkingFamily, the family that turns any network driver into an interface the kernel's BSD layer can use. Several programs then take turns:

```mermaid
flowchart TD
    chip["GMAC chip, or QEMU's sungem"] --> drv["AppleGMACEthernet: the driver"]
    drv --> fam["IONetworkingFamily: an Ethernet interface"]
    fam --> namer["configd, InterfaceNamer: names it en0"]
    namer --> prefs["configd, PreferencesMonitor: a default network configuration"]
    prefs --> ipc["IPConfiguration: an address by DHCP"]
    ipc --> ipmon["configd, IPMonitor: the default route and name servers"]
    ipmon --> resolv["/etc/resolv.conf"]
```

InterfaceNamer gives each interface its BSD name, `en0` for the first Ethernet port, once IOKit has gone quiet, that is, once no driver is still starting; it waits at most 60 seconds. [The clock, restart and power-off](clock-and-power.md#the-60-second-wait) explains that wait, and what ends it. With no saved network preferences, PreferencesMonitor writes a default configuration, in which Ethernet uses DHCP. IPConfiguration, from the bootp project and loaded into configd like a plug-in, asks the network's DHCP server for an address, a router and name servers, and puts the answer in the dynamic store. IPMonitor sees it there, sets the default route and writes the name servers to `/etc/resolv.conf`.

## An SSH login

sshd does not run until someone connects. launchd listens on port 22 itself, as `ssh.plist`'s `Sockets` key asks, and on each connection starts the job. The job is marked `inetdCompatibility`, so launchd starts launchproxy, which accepts the connection, puts it on the new process's standard input and output, and runs the job's program: `sshd-keygen-wrapper`, which makes the host keys if there are none, then runs `sshd -i`, or `sshd -i` itself where `configure-image` could make only some of the keys. launchproxy also gives each connection a security session of its own, with `SessionCreate` ([Security and login sessions](security.md)). On the image, `ssh.plist` stays `Disabled`, as Apple installs it, until `configure-image` turns SSH on, with logins by key only unless it is told to allow passwords ([Making the image](../method/making-the-image.md#setting-it-up)).

```mermaid
sequenceDiagram
    participant C as ssh client
    participant D as launchd
    participant X as launchproxy
    participant S as sshd -i
    participant P as PAM
    participant DS as DirectoryService
    C->>D: connects to port 22
    D->>X: starts the com.openssh.sshd job
    X->>X: accepts the connection
    X->>S: sshd-keygen-wrapper runs sshd -i
    S->>DS: may root use SSH? mbr_user_name_to_uuid
    S->>P: auth phase: pam_securityserver
    P->>DS: checks root's password, through securityd
    P->>DS: if that fails, pam_unix: getpwnam("root"), through Libinfo
    S->>P: account phase: pam_securityserver
    P->>DS: is root's account disabled, or its shell /usr/bin/false?
    S->>P: session phase: pam_launchd
    S->>C: root's shell
```

Before PAM, Apple's sshd checks whether the user may use SSH at all, a service access list kept by DirectoryService, which it reaches through `mbr_user_name_to_uuid`. PAM's `sshd` policy then checks the password, the account and the session, as for the console ([Logins, accounts and passwords](accounts.md)). Its account phase is `pam_securityserver`, as Apple ships it ([D80](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d80), a dropped row, is in [Kinds of deviation](../synthesis/kinds-of-deviation.md)).

sshd needs DirectoryService. Without it, SSH logins fail: sshd's unprivileged child stops at `setgid _sshd 75: No such file or directory`, since inside its chroot it cannot read `/etc/master.passwd`.

## How it is built

- IONetworkingFamily 47.3 and AppleGMACEthernet 159.3.1: each exports and imports the same symbols as Apple's 10.5.8 kext.
- configd 212.2, built after IOSerialFamily, whose headers SystemConfiguration includes ([D60](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d60)): SystemConfiguration.framework, for `ppc` and `ppc64` ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)), its `ppc` slice exporting the same 667 symbols as Apple's 10.5.8 binary, and configd's plug-ins and programs: seven plug-in bundles, and `configd`, `scutil` and `scselect`, which import the same 467, 400 and 41 symbols as Apple's 10.5.8 binaries.
- notify 16: `notifyd`, which imports the same symbols as Apple's 10.5.8 binary, `notifyutil`, and a launchd job identical to Apple's.
- network_cmds (`ifconfig`, `ping`, `netstat`, `route` and 20 more, each importing exactly what Apple's does), OpenSSL 0.9.7, ipsec's `libipsec`, libresolv and tcp_wrappers.
- bootp 170.1: `IPConfiguration.bundle`, `ipconfig` and the BSDP client, which looks for NetBoot servers, and `bootpd`, the DHCP and NetBoot server. `bootpd` links OpenDirectory, so bootp is built after it ([Logins, accounts and passwords](accounts.md); [D66](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d66), a dropped row, is in [Kinds of deviation](../synthesis/kinds-of-deviation.md)).
- OpenSSH 95.1.5, which is OpenSSH 5.1p1: its tools import and export exactly Apple's symbols; its `sshd_config` sets the same options as Leopard's, which is 10.5.0's file, left in place by later updates, and differs from ours only in comments.

DirectoryService and the projects under it, which sshd needs, are in [Logins, accounts and passwords](accounts.md).

## What differs from Apple's

- [D48](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d48): configd gets build dependencies on CF, IOKitUser and Security, whose headers and frameworks it uses and which the build list does not name.
- [D58](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d58): configd_plugins 91 was never published; the plug-ins are built from configd-212.2's `Plugins/`, whose bundles carry version 1.9.2, like Apple's 10.5.8 ones.
- [D59](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d59): IPMonitor includes a header of constants from samba, which samba installs only in its full build, so it is copied into the build environment.
- [D60](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d60): IOSerialFamily's headers are copied from its source, since its header build installs none, and IOSerialFamily becomes a dependency of configd.
- [D61](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d61): configd's programs are built without SCMonitor, a plug-in for the closed UserEventAgent.
- [D63](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d63): network_cmds' `ping6` links `libipsec`, so ipsec, built for that library alone, becomes a dependency.
- [D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69): bootp is built with `RC_RELEASE = Darwin`, which its own script reads to leave out the closed Apple80211 framework; the DHCP client does not read the Wi-Fi network's name.

## How it is proved

### configd and notifyd

In QEMU's `mac99`, on an image with CF, Security, configd's framework and DiskArbitration, but without configd and notifyd, kextd started and stayed up, printing `0 cached, 74 uncached personalities to catalog` and `writing kernel link data to /var/run/mach.sym`, while diskarbitrationd started on demand and exited with status 70, `EX_SOFTWARE`. A boot of the same image on the iMac showed the same. In QEMU again, with notifyd and configd with its plug-ins added, `launchctl list` showed notifyd, kextd, diskarbitrationd and configd running; `scutil --dns` got its answer from configd, `notifyutil -g com.apple.system.timezone` from notifyd, and diskarbitrationd stayed up. On `reboot`, configd logged each plug-in's shutdown and `server shutdown complete`.

### The network in QEMU

AppleGMACEthernet matched QEMU's card and printed its Ethernet address, QEMU's default one. IPConfiguration got `10.0.2.15` from QEMU's DHCP server, configd wrote `nameserver 10.0.2.3` to `/etc/resolv.conf`, `ping` reached the gateway, and `ifconfig` reported `100baseTX <full-duplex>`. `launchctl load -w /System/Library/LaunchDaemons/ssh.plist` made launchd listen on port 22, and a current OpenSSH client got OpenSSH 5.1's banner.

With the directory stack on the image, a current OpenSSH client on the host logged in as root through QEMU's port forward, without anyone touching the guest's console, and ran `uname -a` (`Darwin Kernel Version 9.8.0 … root:xnu-1228.15.4.obj/RELEASE_PPC`), `id`, `ifconfig en0` and `cat /etc/resolv.conf`.

### The network on the iMac

The same image was restored onto the iMac's `Darwin9` partition and started with `-v`, its Ethernet port plugged into a network with a DHCP server. Our IONetworkingFamily 1.6.1 and AppleGMACEthernet 1.5.9f1 loaded, and `en0` came up at `1000baseT <full-duplex,flow-control>`. IPConfiguration got an address from the router by DHCP, and configd made the router the name server, as `scutil --dns` showed.

From another Mac on the network, a current OpenSSH client logged in as root, without anyone touching the iMac's console, and ran `uname -a`, `netstat -rn`, whose default route went through the router, and `ping` to the router, in 0.3 ms, and to `www.apple.com`, whose name resolved through it. `launchctl list` showed configd, notifyd, kextd, diskarbitrationd, DirectoryService, getty and `com.openssh.sshd` running.

These SSH logins ran on images without `pam_securityserver`. SSH logins through it, in QEMU and on the iMac, are proved in [Logins, accounts and passwords](accounts.md#how-it-is-proved).

### sshd's account phase

sshd's account phase is `pam_securityserver`, which refuses disabled accounts and the login shell `/usr/bin/false`. In QEMU, with root's shell set to `/usr/bin/false` by `chsh`, sshd refused root after its password, with `PAM: User account has expired for root`, while the console, whose account phase is `pam_permit`, took the password and the shell ended at once; with `/bin/sh` back, both logged in, before and after a restart. On the iMac, root's SSH logins passed the same account phase, before and after a restart.

### bootpd

In QEMU, `bootpd -d -D` with a `/etc/bootpd.plist` naming one subnet listened on UDP port 67 and logged `server starting`. launchd's job for it, `bootps.plist`, stays `Disabled`, as Apple installs it.

## What is missing

- IPConfiguration does not read the Wi-Fi network's name, since the Apple80211 framework is closed ([D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69)). The Wi-Fi driver itself is [OpenBCM43](../synthesis/openbcm43.md), and [What does not work yet](../synthesis/not-yet.md) lists the open items.

## Where to look

- DEVIATIONS.md: [D58](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d58) to [D61](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d61), [D63](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d63) and [D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69); [D62](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d62), for configd's CF; [D66](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d66) and [D80](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d80), dropped.
- [patches/configd-212.2/](https://github.com/nyg/PowerDarwin/blob/master/patches/configd-212.2/) and [manifest/plists/9A581.plist](https://github.com/nyg/PowerDarwin/blob/master/manifest/plists/9A581.plist).
- [scripts/boot-qemu](https://github.com/nyg/PowerDarwin/blob/master/scripts/boot-qemu): the `sungem` card and the forwarded SSH port.
- In OpenSSH-95.1.5: `launchd-ssh.plist`, `sshd-keygen-wrapper` and `openssh/auth-pam.c`. In launchd-258.25: `launchd/src/launchproxy.c`. In pam-32.1: `pam.d/sshd` and `pam/libpam/pam_dispatch.c`.
