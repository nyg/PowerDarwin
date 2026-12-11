# launchd, startup and the system log

## What you will learn

- What launchd and launchctl do at boot, and where the book lists the steps of the multi-user startup.
- How a job file, such as getty's, tells launchd what to run, and why a new `login:` appears after each logout.
- Why kextd needs DiskArbitration, and why `halt` and `reboot` wait forever without it.
- Which files startup reads that no Root installs, and where `make-test-image` takes them from.
- Which lines a boot leaves in `/var/log/system.log`, and how each was traced to the program that wrote it.

## What works

In QEMU's `mac99` and on an iMac G5 (`PowerMac12,1`), launchd brings the image up from its own files, to a `login:` prompt on the console: launchctl checks and mounts the root volume, runs the audit script with the `rc.common` and `hostconfig` it reads, and loads the jobs, getty's among them. launchctl gives the kernel its `kern.osversion`, `9L30`, from the `SystemVersion.plist` that `make-test-image` writes. kextd stays up, since DiskArbitration is on the image. A boot on the iMac leaves in `/var/log/system.log`, besides informational lines, only lines that come from Apple's own files or code, from a closed program the image lacks, or from a stand-in for a closed or unpublished part ([below](#what-is-left-in-the-system-log)). launchd runs no `/Library/StartupItems`.

## How launchd brings the system up

launchd is process 1 of Mac OS X since 10.4. It replaces `init`, `rc` and `inetd`: every daemon on the system is a job that launchd starts, watches and restarts. At boot, launchd runs `launchctl bootstrap -S System`, and launchctl does what `/etc/rc` did on older systems, in the order that [the boot chain](../background/boot-chain.md#multi-user) lists from launchd 258.25's `launchctl.c`, the last step being to load every job in `/System/Library/LaunchDaemons`, `/Library/LaunchDaemons` and `/etc/mach_init.d`.

### Jobs, and the console's getty

Each job is a property list. In system_cmds 433.8, `com.apple.getty.plist`, labelled `com.apple.getty`, says what to run and when:

```xml
<key>ProgramArguments</key>
<array>
        <string>/usr/libexec/getty</string>
        <string>std.9600</string>
        <string>console</string>
</array>
<key>SessionCreate</key>
<true/>
<key>KeepAlive</key>
<true/>
```

`KeepAlive` makes launchd start getty again whenever it exits, so a new `login:` appears after each logout. `SessionCreate` asks launchd to give the job a new security session through Security.framework ([Security and login sessions](security.md)). Apple installs this job only on embedded systems; `make-test-image` installs it on the image from system_cmds' source, as it is. Nothing asks for an account at boot: `configure-image` makes one before the first boot ([D124](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d124), [Making the image](../method/making-the-image.md#accounts)). What getty and login then do is told in [the boot chain](../background/boot-chain.md#getty-and-login) and [Logins, accounts and passwords](accounts.md). X11apps installs one more job for the console, `org.x.xdm`, which, once turned on, starts xdm and its login screen on the Mac's own screen at boot, with getty's prompt behind it; as installed, launchd does not load it ([X11](x11.md#xdm-at-boot)).

## Files that startup reads

Startup reads three files that no Root of the image installs, so `make-test-image` puts them there:

- launchctl reads `/System/Library/CoreServices/SystemVersion.plist` to set the kernel's `kern.osversion`, and without it logs `Bug: launchctl.c:3061 (23887):9: (versdict = _CFCopySystemVersionDictionary())`. `make-test-image` writes one, naming the product `Darwin`, version `9.8`, build `9L30`, so `sysctl kern.osversion` gives `9L30`.
- launchctl runs system_cmds' `/etc/security/rc.audit` at boot, which reads `/etc/rc.common` before anything else, which reads `/etc/hostconfig`. Both come from launchd's source, where SystemStarter's target installs them, and launchd is built without SystemStarter ([D21](#no-systemstarter-d21)). `make-test-image` copies both from launchd's source.

One job is removed instead. DirectoryServiceDaemon's Root, like Apple's 9J61 one, installs `com.apple.DirectoryServicesInstallDaemon.plist`, a job with the same label as DirectoryService's own, which Leopard's installed system lacks. launchd refuses the second with `com.apple.DirectoryServices: Already loaded`, so `make-test-image` removes the installer job.

## kextd and DiskArbitration

kextd, the kext daemon, keeps the driver caches up to date and loads drivers when user programs ask ([Booting](booting.md#kext_tools-and-the-driver-cache)). It links DiskArbitration.framework, to learn when volumes appear and disappear ([Disks, CDs and file systems](disks.md#diskarbitration)). Without DiskArbitration, kextd dies at every launch:

```text
dyld: Library not loaded: /System/Library/Frameworks/DiskArbitration.framework/Versions/A/DiskArbitration
```

That breaks `halt` and `reboot`. Before anything else, they call `reserve_reboot()`, which asks kextd, through its Mach service, to hold off driver-cache updates while the system goes down. launchd keeps a job's Mach service open even while the job keeps dying, so the request finds the service and waits forever for an answer that no kextd gives, before a single disk is synced. Ctrl-C returns to the shell.

`reboot -l` skips that request. It prints `syncing disks... Killing all processes`, then `done` and `MACH Reboot`. With no driver to restart the machine, the processor then stays in the kernel's `halt_all_cpus`: xnu restarts or powers off a PowerPC Mac only through a hook that the closed ApplePMU and AppleSMU drivers fill, and [The clock, restart and power-off](clock-and-power.md) tells how the image fills it. With DiskArbitration on the image, kextd stays up and plain `reboot` gets its lock.

## What is left in the system log

On the iMac, after the third of three boots of one image, `/var/log/system.log` held, besides informational lines, only these:

| Line | Source |
|---|---|
| launchd: `Unknown key: SHAuthorizationRight`, for `org.ntp.ntpd`, `com.openssh.sshd` and, on an image with CUPS, `org.cups.cupsd` | Apple's job files, which name a key launchd does not know; Leopard logs it too |
| launchd: `Falling back to default Mach exception handler. Could not find: com.apple.ReportCrash.DirectoryService` | ReportCrash, Apple's crash reporter, closed and not on the image |
| configd: `allow_crash_reports bootstrap_look_up() failed: Unknown service name` | the same |
| kernel: `Extension "com.apple.driver.AppleMacRISC4PE" has immediate dependencies on both com.apple.kernel and com.apple.kpi components; use only one style.` | Apple's `Info.plist` for AppleMacRISC4PE, which Leopard's copy shares |
| kernel: `Extension "com.apple.iokit.IOATABlockStorage" has no explicit kernel dependency; using version 6.0.` | Panther's IOATABlockStorage, built because Leopard's was never published ([D40](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d40)) |
| `update: sandbox_init: sandbox is not available in this Darwin build` | our stub for Leopard's closed sandbox library ([D13](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d13)) |

The first boot after a restore adds BootCacheControl's two lines about the missing playlist and launchd's `(com.apple.aslmanager): Throttling respawn`, which Leopard also logs; the second adds BootCache's `hit rate below threshold` ([Booting](booting.md#bootcache)).

Two more kinds of line come from the same causes. Once the image has run for a few minutes, the Ethernet driver, our build of Apple's AppleGMACEthernet, logs `UniNEnet::restartReceiver` and `UniNEnet::restartReceiver - timeout on SoftwareReset` about once a minute, in QEMU and on the iMac ([The clock, restart and power-off](clock-and-power.md#in-qemu-without-and-with-openpmu)). Each console login logs `bootstrap_look_up(com.apple.ReportCrash) failure: Unknown service name (1102)`, since no job holds the name of ReportCrash ([Security and login sessions](security.md#how-it-is-proved)).

### How each line was traced

Each line names the program that wrote it, and the project's sources say where and why:

- launchd writes `Unknown key:` for any key of a job file it has no rule for (launchd-258.25, `launchd_core_logic.c`). `SHAuthorizationRight` is in ntp-37.3's `org.ntp.ntpd.plist` and in OpenSSH-95.1.5's `launchd-ssh.plist`, as Apple ships them, and Leopard's log has the same line. cups-136.18's `org.cups.cupsd.plist` has it too, so an image with CUPS also logs the line for `org.cups.cupsd`, in QEMU as on Leopard ([Mail, printing, NFS and FTP](mail-printing-nfs.md#printing)).
- The two ReportCrash lines are lookups of a Mach service that no job on the image provides, since ReportCrash is closed.
- `com.apple.kpi` libraries are the kernel's stable programming interfaces, and `com.apple.kernel` and its components, such as `com.apple.kernel.libkern`, the older dependency on the whole kernel; the loader wants one style or the other, and only warns when a kext mixes them. The kernel's line about them comes from xnu-1228.15.4's `libsa/kext.cpp`, and AppleMacRISC4PE-204.0.9's `Info.plist` lists `com.apple.kernel.libkern` beside three `com.apple.kpi` libraries, as Leopard's copy does.
- IOATABlockStorage 130.3.1 declares no kernel dependency, and Leopard's loader takes that as `com.apple.kernel` 6.0, as D40 records ([Drivers](drivers.md#panthers-disk-driver-for-leopard-d40)).
- The sandbox line is the message of our own stub, in [replacements/sandbox/sandbox.c](https://github.com/nyg/PowerDarwin/blob/master/replacements/sandbox/sandbox.c), which makes `sandbox_init` fail so that no program believes it is sandboxed ([libSystem, dyld and CoreFoundation](libsystem.md#a-sandbox-that-always-refuses-d13)).

## How it is built

launchd 258.25 is built with `darwinbuild -target=embedded launchd`, without SystemStarter ([D21](#no-systemstarter-d21)), and twice in the build order, the second time after securityd ([darwinbuild](../method/darwinbuild.md#the-build-order)). system_cmds 433.8 holds getty and its job, `reboot` with `reserve_reboot()`, and `rc.audit`. kext_tools 117.4 holds kextd ([Booting](booting.md)), and DiskArbitration its framework and daemon ([Disks, CDs and file systems](disks.md)). `make-test-image` installs the getty job, writes `SystemVersion.plist`, copies `rc.common` and `hostconfig`, and removes DirectoryService's installer job ([Making the image](../method/making-the-image.md)).

## What differs from Apple's

### No SystemStarter (D21)

SystemStarter runs the old `/Library/StartupItems`, and needs `CFNotificationCenter`, part of the closed CoreFoundation only ([libSystem, dyld and CoreFoundation](libsystem.md#corefoundation-and-cf-lite)). The missing part is closed, so, as rule 2 asks, [D21](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d21) leaves the feature out: launchd is built without SystemStarter, and runs no `/Library/StartupItems`.

SystemStarter's target also installs the two files that `/etc/security/rc.audit` needs at every boot: `/etc/rc.common`, which it reads, and `/etc/hostconfig`, which `rc.common` reads. Without them, the boot logs `/etc/security/rc.audit: line 7: /etc/rc.common: No such file or directory`, with launchctl's `Bug: launchctl.c:1474`. So `make-test-image` copies both files from launchd's source, and D21's row says so.

## How it is proved

### In QEMU

In a multi-user boot, launchd ran `launchctl bootstrap -S System`, which checked the root volume with `fsck -p`, mounted it read-write and loaded the LaunchDaemons, and getty printed `Darwin/BSD (localhost) (console)` and `login:`.

A multi-user boot test booted an image with `SystemVersion.plist`, `rc.common` and `hostconfig`, and without DirectoryService's installer job: launchctl's two `Bug:` lines and the `rc.common` and `Already loaded` messages were gone, and `sysctl kern.osversion` gave `9L30`. The startup goes on to getty, which prints `login:` on the console ([Logins, accounts and passwords](accounts.md#in-qemu)).

### On the iMac

Three boots of one image, from the `Darwin9` partition chosen in the Startup Manager, left in `system.log` only the lines of the [table above](#what-is-left-in-the-system-log). That image's PAM files left out `pam_securityserver`, through [D84](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d84), a dropped deviation ([Kinds of deviation](../synthesis/kinds-of-deviation.md)), and no login logged a PAM line.

With DiskArbitration on the image, kextd stayed up, on the iMac as in QEMU ([The clock, restart and power-off](clock-and-power.md#restart-power-off-and-pe_halt_restart)).

## What is missing

- ReportCrash, which is closed: its lines stay in the log.
- `/Library/StartupItems`, which launchd does not run without SystemStarter ([D21](#no-systemstarter-d21)).

## Where to look

- DEVIATIONS.md: [D21](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d21); [D13](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d13) and [D40](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d40), behind lines of the log; [D124](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d124), for the getty job.
- [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image): the getty job, `SystemVersion.plist`, `rc.common`, `hostconfig` and the installer job.
- [replacements/sandbox/sandbox.c](https://github.com/nyg/PowerDarwin/blob/master/replacements/sandbox/sandbox.c).
- In launchd-258.25: `launchd/src/launchctl.c` (`system_specific_bootstrap`, `do_potential_fsck`), `launchd/src/launchd_core_logic.c` (`Unknown key:`), `rc.common` and `hostconfig`.
- In system_cmds-433.8: `getty.tproj/com.apple.getty.plist`, `reboot.tproj/reboot.c` (`reserve_reboot`), `auditd.tproj/rc.audit`.
- In kext_tools-117.4: `watchvol.c`. In xnu-1228.15.4: `libsa/kext.cpp`. In AppleMacRISC4PE-204.0.9: `Info.plist`.
- In ntp-37.3: `org.ntp.ntpd.plist`. In OpenSSH-95.1.5: `launchd-ssh.plist`.
