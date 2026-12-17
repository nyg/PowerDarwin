# The clock, restart and power-off

## What you will learn

- How a computer keeps the date while it is switched off and how it switches itself off, and which chip does both on an iMac G5 (`PowerMac12,1`) and in QEMU's `mac99`.
- The two hooks through which the kernel reads the clock, restarts and powers off, and the two IOKit resources, `IORTC` and `IOPMU`, for which the kernel and the processor's driver wait.
- What a system shows without a driver for that chip: a clock that starts in 1970, a `reboot` that never restarts, and a 60-second wait at boot, and how that wait was traced to the processor's driver.
- How the clock is set from the network at boot, why `ntpd-wrapper` waits for DNS ([D83](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d83)), how a success that logs nothing was proved, and how the time zone is chosen.
- What `pmset` and the PowerManagement bundle of configd keep, and what they lack without the smart battery's driver and distributed notifications.

## What works

On the iMac, OpenSMU, the project's driver for the SMU, gives the kernel the date at boot and writes it back to the hardware when the time is set; `reboot` restarts the iMac and `shutdown -h now` switches it off. Darwin 9 and Leopard read and write that clock in the same way, so each finds the time the other set. Nothing waits at boot: `en0` is named and configured 2 seconds after the kernel's first message.

In QEMU, OpenPMU, the project's driver for the PMU, does the same: the kernel's first line is dated with the host's time, `shutdown -h now` ends QEMU, `reboot` boots it again, and nothing waits at boot.

At boot, `ntpd-wrapper` waits for the network and for DNS, then `ntpdate` sets the clock from a time server. `date` gives local time, in the zone that `/etc/localtime` names.

In QEMU, `pmset` reads and changes the power settings, and schedules a wake or a power-off, which configd's PowerManagement bundle keeps.

## Keeping time and switching off

### Keeping time with the power off

A running kernel keeps time with the processor's own timers, which count while the machine runs and stop when it stops. To know the date at boot, a computer has a second clock, the real-time clock, which keeps counting on a battery or on the standby power that a plugged-in machine always has. The kernel reads the real-time clock once at boot, and writes to it when the time is set, by `date` or by NTP, so that the next boot starts from the right time.

### Switching off

A program cannot cut its own power: the moment it did, it would stop. A computer therefore has a small part that stays powered while the machine is "off", watches the power button, and switches the power supply on and off. To restart or power off, the kernel finishes its work, then asks that part to switch the power off, or off and on again.

### The power controller

On the iMac, both jobs belong to the SMU, the system management unit: a small processor on the logic board, with its own firmware, that keeps the real-time clock, switches the power, and also reads temperature sensors and drives the fans ([Heat](heat.md)). Many earlier PowerPC Macs, and QEMU, have a PMU instead, an older chip for the same jobs; [PowerPC Macs](../background/powerpc-macs.md) says which Mac has which.

The kernel talks to either chip through a driver, as it does to any device ([Hardware and boot basics](../background/hardware-basics.md)). Leopard's drivers for them, AppleSMU and ApplePMU, are closed: Leopard ships them as binaries, and Apple never published their source. The project's rule 5 keeps every Apple binary off the image ([The rules](../method/rules.md#rule-5-open-source-only-in-the-image)), so the image has drivers of its own: [OpenSMU](../synthesis/opensmu.md) for the SMU and [OpenPMU](openpmu.md) for the PMU. This chapter tells what the kernel asks of such a driver; their chapters tell how each talks to its chip.

## What the kernel asks of the driver

### Two hooks

xnu does not know how a given Mac reads its clock or switches off. It leaves both to the platform expert, the part of the kernel that knows the machine's model, and the platform expert in turn leaves them to whichever driver handles the clock and power chip. The link is two function pointers in the kernel, `PE_read_write_time_of_day` and `PE_halt_restart`, which start empty; the driver fills them in when it starts. On Leopard, AppleSMU or ApplePMU fills them; on the image, OpenSMU or OpenPMU. Without such a driver, they stay empty.

Both of the project's drivers have `OSBundleRequired` set to `Root`, so they are in the driver cache and start before the kernel first asks for the time.

### The clock and `IORTC`

At boot, the kernel asks ApplePlatformExpert, its platform expert for Apple's PowerPC Macs, for the time. ApplePlatformExpert first waits for an IOKit resource named `IORTC`, a name that the clock's driver publishes once it is ready, and gives up after 30 seconds (its comment says 15, its code says 30). Only then does it call `PE_read_write_time_of_day`.

The hook gives the time as one number: seconds since 1 January 1904, the epoch of the classic Mac OS, in local time. ApplePlatformExpert subtracts the time-zone offset, which it reads from XPRAM, a small area of NVRAM kept from the classic Mac OS, and the 2,082,844,800 seconds from 1904 to 1970, to get Unix time. The SMU keeps the date in another form, which OpenSMU converts ([OpenSMU](../synthesis/opensmu.md#the-clock)); the PMU keeps that number as it is ([OpenPMU](openpmu.md#the-clock)).

Without a driver, ApplePlatformExpert waits those 30 seconds and logs:

```text
ApplePlatformExpert::getGMTTimeOfDay can not provide time of day RTC did not show up
```

It then returns 0, which the kernel takes as zero seconds since the Unix epoch: the clock starts at 1 January 1970. On the iMac, ntpd corrected it about four and a half minutes after boot with `ntpd[23]: time reset +1795261981.720796 s`, a jump of nearly 57 years, and the clock forgot it again at the next boot, since nothing could write it to the hardware. In QEMU, every log line until ntpd's first step was dated `Jan  1 01:00`, and every later setting of the clock logged `ApplePlatformExpert::setGMTTimeOfDay can not set time of day RTC did not show up`.

### Restart, power-off and `PE_halt_restart`

`reboot` and `shutdown -h now` both end in the kernel. `reboot` and `halt` first ask kextd, through `reserve_reboot()`, to hold off driver-cache updates while the system goes down ([launchd, startup and the system log](startup.md)). On the image, kextd starts and stays up (in QEMU, `launchctl list` showed it as process 10; [Ethernet, DHCP and SSH](network.md#configd-and-notifyd)), so they get that lock. `reboot` and `shutdown -h now` then hand the shutdown to launchd through `reboot2()`; launchd stops every job and makes the `reboot` system call. In the kernel, `boot()` syncs the disks, unmounts the file systems and calls Mach's `host_reboot`, which ends in `halt_all_cpus`, in `osfmk/ppc/model_dep.c` of xnu-1228.15.4:

```c
void
halt_all_cpus(boolean_t	reboot)
{
	if(reboot)
	{
		printf("MACH Reboot\n");
		PEHaltRestart(kPERestartCPU);
	}
	else
	{
		printf("CPU halted\n");
		PEHaltRestart(kPEHaltCPU);
	} 
	while(1);
}
```

`PEHaltRestart` calls `PE_halt_restart` if a driver has set it. If not, it returns at once, and the kernel loops forever in `while(1);`, with the machine still switched on. On the iMac without a driver, `reboot` printed `syncing disks... Killing all processes`, then `continuing`, `done` and `MACH Reboot`, and `halt` stopped at `CPU halted`. The USB driver, still running, then repeated this line until the iMac was switched off by hand:

```text
USBF: 328.700 OHCI driver: OHCIRootHubPortPower bit not sticking (0). Retrying.
```

With no driver to power off the machine, the kernel's threads keep running, and the root hub's ports had lost their power. In QEMU without a driver, `shutdown -h now` ended at `CPU halted` and `reboot` at `MACH Reboot`, with QEMU still running.

With a driver, the hook switches the power off. On the iMac:

```mermaid
sequenceDiagram
    participant S as shutdown -h now
    participant L as launchd
    participant K as kernel
    participant P as platform expert
    participant O as OpenSMU
    participant U as SMU
    S->>L: reboot2(RB_HALT)
    L->>L: stops every job
    L->>K: reboot(RB_HALT)
    K->>K: boot(): syncs disks, unmounts
    K->>K: halt_all_cpus: prints "CPU halted"
    K->>P: PEHaltRestart(kPEHaltCPU)
    P->>O: PE_halt_restart
    O->>U: command 0xaa "SHUTDOWN"
    U->>U: switches the power off
```

Without a driver, the arrow from the platform expert to OpenSMU does not exist, and the sequence ends at `CPU halted`. In QEMU, OpenPMU sends the PMU its own command instead ([OpenPMU](openpmu.md#restart-and-power-off)).

## The 60-second wait

### What is seen

Without a driver that ends the processor driver's wait, below, the Ethernet port gets its name, `en0`, only a minute after boot, in QEMU and on the iMac alike. configd logs:

```text
InterfaceNamer: timed out waiting for IOKit to quiesce
```

and kextd, the daemon that loads kexts, logs `IOKitWaitQuiet() timed out waiting to write kernel symbols`. Everything that needs the network waits for that minute, `ntpdate` among them.

### IOKit going quiet

At boot, IOKit builds its tree of devices from the device tree, and matches drivers to each node, or nub ([the boot chain](../background/boot-chain.md)). While IOKit matches drivers to a nub, and while the `start` function of the driver it chose runs, the nub is busy, and so is every entry above it, up to the root of the IORegistry. When nothing is busy any more, IOKit is quiet: every device present has found its driver. `IOKitWaitQuiet` waits for that moment.

InterfaceNamer, the configd plug-in that gives network interfaces their names, waits for IOKit to go quiet before it names them, for at most 60 seconds (`WAIT_QUIET_TIMEOUT_DEFAULT` in configd-212.2, `Plugins/InterfaceNamer/ifnamer.c`). When that time runs out it logs the line above, lists the services still busy, and goes on. So something stays busy for good.

### Finding the busy service

In a multi-user boot in QEMU without OpenPMU, the list at the end of the wait named one service:

```text
PowerMac3,1/MacRISC2PE/PowerPC,G4@0 [1]
```

It is the nub of the processor. The iMac's `Darwin9` partition, booted without `IOPMU`, held the same in its log: `PowerMac12,1/MacRISC4PE/PowerPC,G5@0 [1]`.

The processor's driver comes with the platform driver: AppleMacRISC4PE on the iMac, AppleMacRISC2PE in QEMU. Each waits in its `start` for the power controller's driver, in its own way.

### On the iMac: the resource `IOPMU`

Near the end of `MacRISC4CPU::start`, in AppleMacRISC4PE-204.0.9's `MacRISC4CPU.cpp`:

```cpp
    // Finds PMU so in quiesce we can put the machine to sleep.
    // I can not put these calls there because quiesce runs in interrupt
    // context and waitForService may block.
	if (!pmu) {

		service = waitForService(resourceMatching("IOPMU"));
		if (service) 
			if (!(pmu = OSDynamicCast (IOService, service->getProperty("IOPMU")))) return false;
	}
```

`waitForService` without a time-out waits until something publishes the IOKit resource `IOPMU`, the name by which the driver of a Mac's power controller announces itself. On Leopard, AppleSMU publishes it. Without it, `start` never returns, the processor's nub stays busy, and IOKit never goes quiet. The processor itself runs on: the wait only keeps the driver's `start` from returning.

OpenSMU publishes `IOPMU`, as it publishes `IORTC`. MacRISC4CPU then keeps OpenSMU as its "PMU", but it and AppleU3, the platform driver's class for the north bridge, call it only to put the machine to sleep (`sleepNow`) or to change the processor's speed (`setSpeedNow`). This image does neither, so OpenSMU handles none of those calls. OpenPMU publishes `IOPMU` too, for the G5 Macs that have a PMU.

### In QEMU: a class named `ApplePMU`

QEMU's machine is a MacRISC2 Mac with a PMU, and its processor driver, `MacRISC2CPU`, waits in its `start` in another way, in AppleMacRISC2PE-187.0.5's `MacRISC2CPU.cpp`:

```cpp
    pmu = waitForService(serviceMatching("ApplePMU"));
	uniN = waitForService(serviceMatching("AppleUniN"));
    if ((pmu == 0) || (uniN == 0)) return false;
```

`serviceMatching("ApplePMU")` matches a registered service of the class `ApplePMU` or of any class derived from it. On the iMac, AppleMacRISC4PE waits for a resource instead, which OpenSMU can publish under any class name; here only a class with Apple's name will do. So OpenPMU's class derives from an empty class named `ApplePMU`, and when OpenPMU registers itself, this wait ends ([OpenPMU](openpmu.md#two-classes-one-name)).

## The clock from the network at boot

### `ntpd-wrapper`

ntpd sets the clock from a time server and keeps it right ([Everyday commands](commands.md)). Its launchd job runs ntp-37.3's `ntpd-wrapper`, a short script that waits for the network in one line before it sets the clock:

```sh
ipconfig waitall
ntpdate -bvs
```

`ipconfig waitall` waits only for the interfaces that IPConfiguration, the configd plug-in that configures addresses, found configured when it started, and `en0` comes a moment later, so on its own the line does not wait for `en0`. The image's `ntpd-wrapper` also waits, for up to 30 seconds, until names can be looked up ([D83](#ntpd-wrapper-waits-for-dns-d83)); `ntpdate -bvs` then sets the clock in one step, and the kernel writes the new time to the hardware through the driver's hook.

### A success that logs nothing

`ntpdate` logs nothing when it succeeds. Its `step time server` message is at the level `LOG_INFO`, to which Apple's `NLS_EAP.patch` in ntp-37.3 lowers it, and `/etc/syslog.conf` keeps only `notice` and above. Its success shows only in the clock itself, which is how it is proved ([below](#on-the-imac-the-clock-from-the-network)).

## The time zone

The kernel keeps time in UTC, and programs show local time through `/etc/localtime`, a link to a compiled time zone in `/usr/share/zoneinfo`. `zic`, from system_cmds, compiles those files from the tz database, which TimeZoneData 19 installs as two tarballs, `tzcode2009i` and `tzdata2009j`, in `/usr/local/share/tz`. Those tarballs are the same files as in Apple's 9L30 Root, and `zic` compiles from our copy.

system_cmds' `zic.tproj/Makefile` links `/etc/localtime` to `US/Pacific`. [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image) replaces the link with a link to the zone of `--time-zone`, by default the build machine's own, UTC in a release image, or UTC if the image has no such zone, and `install-image` asks for the zone ([Making the image](../method/making-the-image.md#installing-it)). `date` then gives local time.

## Power settings and `pmset`

The project PowerManagement 158.10.9 gives `pmset`, a bundle that configd loads, `PowerManagement.bundle`, and `ioupsd`, which watches a UPS on USB. `pmset` writes the settings, such as when the display or the disks sleep, into `/Library/Preferences/SystemConfiguration/com.apple.PowerManagement.plist`, and a scheduled wake or power-off into `com.apple.AutoWake.plist` beside it. The bundle reads those files, hands the settings to the kernel's power management, and publishes the current ones, with the assertions that keep the machine awake, under `State:/IOKit/PowerManagement` in configd's store, which `pmset -g` and `scutil` read.

`pmset -g cap` lists the settings that the machine supports. In QEMU these are `displaysleep`, `disksleep`, `sleep`, `womp`, which wakes the machine for a packet on the network, and `powerbutton`. Without a battery, `pmset -g ps` says `Currently drawing from 'AC Power'`.

## How it is built

- OpenSMU and OpenPMU are kexts of the project's own, in `replacements/`, built by darwinbuild like Apple's kexts ([OpenSMU](../synthesis/opensmu.md#how-it-is-built), [OpenPMU](openpmu.md#how-it-is-built)). `make-test-image` copies OpenPMU onto the image after OpenSMU; each starts only on its own chip.
- ntp 37.3, with D83's patch, gives `ntpd`, `ntpdate` and `ntpd-wrapper`.
- TimeZoneData 19 builds in 33 seconds and installs the tz database; system_cmds builds `zic`.
- PowerManagement 158.10.9 builds in 20 seconds, with the two patches of [D155](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d155) and [D156](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d156).

## What differs from Apple's

### OpenSMU, a driver for the SMU (D81)

AppleSMU is closed, and rule 5 keeps it off the image, so on the iMac nothing fills the two hooks or publishes the two resources: the kernel logs `ApplePlatformExpert::getGMTTimeOfDay can not provide time of day RTC did not show up`, `reboot` stops at `MACH Reboot`, `halt` at `CPU halted`, and configd logs `InterfaceNamer: timed out waiting for IOKit to quiesce`. Apple never published AppleSMU's source, so rule 2 leaves one way: a replacement ([The rules](../method/rules.md#rule-2-the-smallest-fix-in-this-order)). [D81](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d81) is OpenSMU, a new kext under the MIT licence. It fills `PE_read_write_time_of_day` and `PE_halt_restart`, publishes `IORTC`, and, with two lines of [OpenSMU.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenSMU/OpenSMU.cpp), publishes `IOPMU`. [OpenSMU](../synthesis/opensmu.md) gives the whole driver, its fans included.

### OpenPMU, a driver for the PMU (D118)

ApplePMU is closed too, and no release of Apple's source holds it ([OpenPMU](openpmu.md#applepmu-replaced-by-openpmu-d118)). Without it, QEMU shows the same three symptoms: `RTC did not show up`, `CPU halted` and `MACH Reboot` with QEMU still running, and the 60-second wait, here for a class named `ApplePMU`. [D118](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d118) is OpenPMU, a new kext under the MIT licence: it fills the same two hooks, publishes the same two resources, and derives its class from one named `ApplePMU`, so that `MacRISC2CPU`'s wait ends.

### `ntpd-wrapper` waits for DNS (D83)

`ipconfig waitall` returns before `en0` can reach a server. On the first boot after a restore, the image has no network preferences yet, so IPConfiguration finds no configured interface and `ipconfig waitall` returns at once. On the second boot, `en0` was attached a moment after IPConfiguration started: `ntpdate` ran in the second `en0` was attached, 4 seconds before its link was up. So on the iMac, with the network up in seconds, `ntpdate` still failed at boot:

```text
ntpdate[34]: can't find host time.euro.apple.com
```

Leopard's own `ntpdate` fails at boot in the same way ([below](#on-the-imac-the-clock-restart-and-power-off)).

Apple fixed this in ntp-45.1, the version of Mac OS X 10.6, whose `ntpd-wrapper` also waits for DNS. Rule 2 ([The rules](../method/rules.md#rule-2-the-smallest-fix-in-this-order)) prefers such a backport to a new patch, so [D83](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d83), [0001-ntpd-wrapper-wait-for-dns.patch](https://github.com/nyg/PowerDarwin/blob/master/patches/ntp-37.3/0001-ntpd-wrapper-wait-for-dns.patch), takes that wait into ntp-37.3:

```sh
DEADLINE=$((SECONDS+TIMEOUT))
for (( CURTIMEOUT=TIMEOUT; SECONDS < DEADLINE; CURTIMEOUT=DEADLINE-SECONDS )); do
    if scutil -w ${KEY} -t ${CURTIMEOUT}; then
	if [[ -f ${DNS} ]]; then 
	    break;
	fi			# else retry false alarms
    else
	logger -p daemon.err "$0: scutil key ${KEY} not present after ${TIMEOUT} seconds"
	break;
    fi
done
```

For up to 30 seconds it waits for the key `State:/Network/Global/DNS` in configd's store and for the file `/var/run/resolv.conf`, which together mean that names can be looked up. ntp-45.1 also replaces `ntpdate` with `sntp`; that part is not taken. The time-out message goes through `logger`, which remote_cmds puts on the image ([Everyday commands](commands.md)).

### PowerManagement without the smart battery (D155)

PowerManagement's aggregate target, the Xcode target that builds the project's others, also builds `AppleSmartBatteryManager`, a driver for a smart battery that an SMBus controller (`IOSMBusController`) reports, which stops:

```text
AppleSmartBatteryManager.h:28:43: error: IOKit/smbus/IOSMBusController.h: No such file or directory
```

`IOSMBusController.h` is not in Leopard's Kernel.framework. [D155](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d155) takes the driver out of the aggregate target, which still builds `pmset`, the bundle, `ioupsd` and `upsshutdown`. The header is in no project of the build list, so rule 2 leaves the driver out, and changing the aggregate target is the smallest change that does.

### The bundle without distributed notifications (D156)

The bundle stops where it posts a distributed notification, which the image's CoreFoundation, CF-Lite, does not have:

```text
pmconfigd.c:149: error: syntax error before 'center'
```

[D156](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d156) puts each use of `CFNotificationCenter` in the bundle between `#ifdef __COREFOUNDATION_CFNOTIFICATIONCENTER__` and `#endif`, as [D28](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d28) and [D50](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d50) do elsewhere. The bundle then no longer hears that the time zone changed, so it passes a new zone to the kernel only at boot, at sleep and when the display sleeps, and it posts `com.apple.powermanager.action`, the notice of a scheduled sleep, restart or power-off, to no one.

## How it is proved

QEMU has no SMU, so OpenSMU has nothing to start on there, and its part was tested on the iMac only. The iMac has no PMU, so OpenPMU's part was tested in QEMU only.

### On the iMac: the clock, restart and power-off

This test ran a version of OpenSMU with the clock, restart and power-off only: no fan thread and no `IOPMU`.

1. The image, with `OpenSMU.kext`, was restored onto the iMac's `Darwin9` partition and chosen in the Startup Manager. OpenSMU loaded (`OpenSMU: command buffer at 0x0627f000`), and the kernel did not wait 30 seconds for the clock.
2. Two minutes after boot, before ntpd had set anything, `date` was 1 second off another Mac's clock: the time came from the hardware.
3. `ntpdate -u -b time.euro.apple.com` stepped the clock by 1.9 seconds, and the kernel wrote the new time to the SMU through OpenSMU.
4. `reboot` restarted the iMac, which started Leopard, its default system, 35 seconds later. Leopard's own `ntpdate` failed at boot (`no servers can be used`), so its clock came only from the hardware, read by Apple's AppleSMU from what OpenSMU had written: it matched the other Mac's to the second.
5. Started again from the Startup Manager, Darwin 9 read the clock 1 second off again.
6. `shutdown -h now` switched the iMac off, as seen at the machine, and it stopped answering ping 33 seconds later.

### On the iMac: the 60-second wait

The iMac was booted without `IOPMU` and with OpenSMU publishing it. Counted from the kernel's first message:

| | Without `IOPMU` | With `IOPMU` |
|---|---|---|
| `en0` | named at 60 seconds, after `InterfaceNamer: timed out waiting for IOKit to quiesce` | named and configured at 2 seconds |
| kextd writes the kernel's symbols, which it needs to link kexts | at 51 seconds, after `IOKitWaitQuiet() timed out waiting to write kernel symbols` | at 12 seconds, with no time-out |

With `IOPMU`, `ioreg` showed no busy service 42 seconds after boot, the gigabit link was up 5 seconds after the kernel's first message, and configd set the host name from DHCP at 11 seconds.

### On the iMac: the clock from the network

In three boots of the iMac with D83, DNS was ready 9 seconds after the kernel's first message, `ntpd-wrapper` then ran `ntpdate`, and neither `ntpdate` nor ntpd logged an error. Nor did `ntpdate` log success, as [above](#a-success-that-logs-nothing). Run by hand, `ntpdate -u -bvs time.euro.apple.com` returned 0 and logged nothing either.

So the proof is indirect. The kernel starts its clock on a whole second from the SMU (`kern.boottime` has `usec = 0`), so without `ntpdate` the clock would start up to a second off. ntpd then logged no `time reset`, and its first sample was 0.040 ms off the server: something had set the clock to well under a millisecond before ntpd started, and only `ntpdate` runs in between. On the next two boots ntpd's first sample was −0.408 and 0.027 ms off.

### In QEMU: without and with OpenPMU

Two images were booted with `scripts/boot-qemu` and checked over SSH with `scripts/ssh-root`: one without OpenPMU, and the same with OpenPMU and OpenRadeonPM, which finds no ATI GPU in QEMU and does not load.

| Check | Without OpenPMU | With OpenPMU |
|---|---|---|
| the clock at boot | `RTC did not show up`; the log dated `Jan  1 01:00` until ntpd's first step | no RTC message; the kernel's first line dated with the host's time, 19 seconds after QEMU started |
| `IORTC`, `IOPMU`, `ioreg -c ApplePMU` | none | both resources published by OpenPMU; `ioreg -c ApplePMU` finds `OpenPMU` on the `pmu` nub; the log has `OpenPMU: PMU at 0x80016000 answers` |
| the network | `InterfaceNamer: timed out waiting for IOKit to quiesce`, the processor's nub busy | no time-out; `en0`'s link up 1 to 5 seconds after the kernel's first line |
| kextd | `IOKitWaitQuiet() timed out waiting to write kernel symbols` | symbols written 12 to 15 seconds after the kernel's first line |
| SSH login, counted from QEMU's start, with the host keys already made | 112 and 85 seconds, in two boots | 30 and 31 seconds, in two boots |
| `shutdown -h now` | `CPU halted`, QEMU still running | QEMU ended 5 and 2 seconds after the command, in two tries |
| `reboot` | `MACH Reboot`, QEMU still running | the same QEMU process booted again: the kernel's first line 21 seconds after the command, SSH 28 seconds after it |

The clock was also set and read back. `date` set it 2 hours ahead, which ApplePlatformExpert passes to OpenPMU's command `0x30`; after `reboot`, the new kernel's first line was dated 2 hours ahead, so the time came back from the PMU, and `ntpdate` then stepped it back.

`system.log` of the first boot with OpenPMU, against the first boot without, lost the RTC, InterfaceNamer and kextd lines above and gained one: `OpenPMU: PMU at 0x80016000 answers`. Both images also log `UniNEnet::restartReceiver` and `UniNEnet::restartReceiver - timeout on SoftwareReset` about once a minute once they have run for a few minutes, the image without OpenPMU 5 times in the 6 minutes of its last boot; the image logs them on the iMac too ([Heat](heat.md)). They come from the Ethernet driver, not from OpenPMU.

An image with the link to the build machine's zone, booted in QEMU, gave local time with `date`.

### In QEMU: `pmset`

On a test image that `check-image` found built but for `make-test-image`'s own files, configd loaded the bundle, which published `State:/IOKit/PowerManagement/CurrentSettings` and `Assertions`. `pmset -g` printed the settings, `pmset -a displaysleep 7` changed one and wrote it into `com.apple.PowerManagement.plist`, after which `pmset -g` printed the new value. `pmset schedule wake` added a wake that `pmset -g sched` listed, and `pmset schedule cancel wake` removed it.

Against Leopard 10.5.8's binaries ([How testing is done](../method/testing.md#comparing-with-leopards-binaries), [Binaries compared with Leopard's](../reference/binaries.md)), `ioupsd` has the same instructions and strings. Leopard's `pmset` accepts four settings of hibernation, `hibernatemode`, `hibernatefile`, `hibernatefreeratio` and `hibernatefreetime`, which its manual page describes and the published `pmset.c` lacks, so ours lacks them. Leopard's bundle holds strings for a battery's health, such as `Fair`, `Poor` and `DesignCycleCount`, which the published source lacks too, and D156's notice.

## What is missing

- Sleep, wake and changes of the processor's speed: neither OpenSMU nor OpenPMU handles `sleepNow` or `setSpeedNow`.
- OpenSMU replaces only what the image needs from AppleSMU. It publishes no nubs for the fans, the sensors or the SMU's own I²C buses ([OpenSMU](../synthesis/opensmu.md#what-is-missing)).
- Hibernation settings in `pmset`, which the published source lacks.
- No real PMU Mac has run OpenPMU, and the clock's time-zone offset in XPRAM is untested on a Mac whose hardware clock Mac OS set to local time ([OpenPMU](openpmu.md#what-is-missing)).

## Where to look

- [OpenSMU](../synthesis/opensmu.md) and [OpenPMU](openpmu.md), for the two drivers.
- [replacements/OpenSMU/OpenSMU.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenSMU/OpenSMU.cpp) (the clock, restart and power-off, `IORTC` and `IOPMU`), [replacements/OpenPMU/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenPMU/).
- [D81](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d81), [D83](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d83), [D118](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d118), [D155](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d155) and [D156](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d156) in DEVIATIONS.md; [patches/PowerManagement-158.10.9/](https://github.com/nyg/PowerDarwin/blob/master/patches/PowerManagement-158.10.9/).
- [patches/ntp-37.3/0001-ntpd-wrapper-wait-for-dns.patch](https://github.com/nyg/PowerDarwin/blob/master/patches/ntp-37.3/0001-ntpd-wrapper-wait-for-dns.patch), [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image) (`/etc/localtime`), [scripts/boot-qemu](https://github.com/nyg/PowerDarwin/blob/master/scripts/boot-qemu) (`via=pmu`), [hardware/qemu-mac99.md](https://github.com/nyg/PowerDarwin/blob/master/hardware/qemu-mac99.md).
- In xnu-1228.15.4: `iokit/Drivers/platform/drvApplePlatformExpert/ApplePlatformExpert.cpp` (the clock and the wait for `IORTC`), `iokit/Kernel/IOPlatformExpert.cpp` (`PE_halt_restart`), `osfmk/ppc/model_dep.c` (`halt_all_cpus`), `bsd/kern/kern_shutdown.c` (`boot()`).
- In PowerManagement-158.10.9: `pmset/pmset.c`, `pmconfigd/pmconfigd.c` and `pmconfigd/PrivateLib.c`.
- In system_cmds-433.8: `shutdown.tproj/shutdown.c`, `reboot.tproj/reboot.c` (`reserve_reboot`) and `zic.tproj/Makefile`.
- In AppleMacRISC4PE-204.0.9: `MacRISC4CPU.cpp`. In AppleMacRISC2PE-187.0.5: `MacRISC2CPU.cpp`. In configd-212.2: `Plugins/InterfaceNamer/ifnamer.c`. In ntp-37.3: `ntpd-wrapper` and `patches/NLS_EAP.patch`.
