# What does not work yet

## What you will learn

- What PowerDarwin leaves open, by subject: drivers and devices, machines, the userland, and a Darwin after 9.
- What each open item would take, from what the repo already records.
- Which closed parts stand behind most of them.
- Which chapter tells each subject in full.

This chapter lists what PowerDarwin does not do on QEMU's `mac99` and on an iMac G5 (`PowerMac12,1`), and what each item would take. Every item is an idea, not a commitment.

## Drivers and devices

### FireWire

OpenFWOHCI, a subclass of IOFireWireFamily's `IOFireWireLink`, stands in for `AppleFWOHCI`, the closed driver of the iMac's FireWire controller, and the project writes the class that IOFireWireFamily's published source leaves out ([FireWire](../system/firewire.md)). With no device attached, the bus comes up on the iMac. What is left is a test with a FireWire disk that holds nothing of value: its config ROM, an SBP-2 login, mounting it read-only and then read-write, unplugging it, and a restart with it attached. Isochronous transfers, the steady streams of audio and video devices, are not written.

### Bluetooth

A keyboard paired under Leopard types on the iMac's console, because the Bluetooth module starts in a mode in which it acts as a USB keyboard. Pairing a new one without Leopard, and everything but keyboards and mice, need code that does not exist, while pairing under Leopard needs none. [Bluetooth](bluetooth.md) says what each route would take: the smallest is a program that switches the module to HCI mode, pairs a keyboard and switches it back, with no firmware, no kernel code and no exception to the rules.

### Wi-Fi

PowerDarwin joins a WPA2 network at boot ([OpenBCM43: Wi-Fi](openbcm43.md)). What is left: a loss by missing beacons that happens by itself, which only a build for tests and an earlier version of the driver have met ([How it is proved](openbcm43.md#on-the-imac)), and use over days; roaming between access points of one network; WPA3, hidden networks, networks with a TKIP group key, and 802.1X; and the calibration of the radio's local oscillator, which the chip's other drivers run at each attenuation for a cleaner signal. An open library with the four Apple80211 calls that bootp makes would give IPConfiguration the network's name back and drop [D69](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d69); with the rest of Apple80211's calls, eap8021x 49.9, Leopard's 802.1X, could serve WPA2-Enterprise. bwn drives the BCM4306 of other Macs' AirPort Extreme cards with the same code, so OpenBCM43 could be extended to those whose 802.11 core is of revision 5 or later; [Wi-Fi](wifi.md) lists which Macs carry what, and the ways that were compared.

### Sleep

The iMac does not sleep. On Leopard that is AppleSMU's work, which is closed, and neither [OpenSMU](opensmu.md) nor [OpenPMU](../system/openpmu.md) has any code for it ([What stays closed](what-stays-closed.md)).

### Graphics

The image has no driver for the GPU itself: Leopard's, `ATIRadeon9700`, is closed, and the screen comes from the display driver that the GPU's firmware brings along, with no acceleration and no brightness control ([Heat](../system/heat.md#the-gpu-and-its-screen), [What stays closed](what-stays-closed.md)).

X11 draws on the machine's own screen through XDarwin, X.Org's X server for IOKit, which takes the place of Xquartz, Leopard's server that draws through the closed window server. xdm's launchd job, which the image has turned off, starts xdm and XDarwin at boot once turned on. OpenGL draws in software, through Mesa ([X11](../system/x11.md#what-is-missing)).

### CDs, DVDs and UDF

No test has read an audio CD, and the iMac's own optical drive did not see a DVD even under Leopard. Leopard's UDF is closed and no Darwin release published one, so a disc with only a UDF volume is ejected, and a bridge disc mounts through its ISO 9660 volume ([Disks, CDs and file systems](../system/disks.md)). An open UDF could be a port of FreeBSD's `sys/fs/udf`, under a BSD licence: about 3,500 lines that read UDF's physical and sparable partitions, but neither the virtual allocation table of discs written in increments nor the metadata partition of UDF 2.50 and later, which Blu-ray discs use. Like msdosfs 136.6, it would need a kext, a `udf.fs` bundle with its probe, and `mount_udf`.

### Sound

No test has used the line input, and AppleOnboardAudio's DSP has empty sources. CoreAudio is closed: `openplay` plays or records a sound, and no more, and a sound server for other programs would be new code ([D95](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d95), [Sound](../system/sound.md)).

### Unpublished sources

Panther's IOATABlockStorage 130.3.1 and IOSCSIArchitectureModelFamily 139.0.2 stand in for Leopard's 200.1.8 and 200.3.6, which Apple never published ([D40](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d40), [D85](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d85); [Drivers](../system/drivers.md), [Disks, CDs and file systems](../system/disks.md)). If either source ever appears, the project would build it, drop the stand-in and the deviations around it, and compare the result with Leopard's binary. AppleMacRISC4PE builds with 66 register values that no published header defines ([D39](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d39)), and the published source leaves parts of five of its functions out; only a model-name line in panic logs applies to the iMac, so what the others lack can matter only on other Macs.

## Machines

### Other PowerPC Macs

The image is built for PowerPC Macs, not for one model, but only the iMac has run it. Another Mac needs four things:

- its platform driver, AppleMacRISC2PE or AppleMacRISC4PE, both built here ([Drivers](../system/drivers.md));
- a driver for its power controller: [OpenSMU](opensmu.md) for an SMU, or [OpenPMU](../system/openpmu.md) for a PMU, which only QEMU has run;
- on an SMU Mac, its own fans, sensors and temperatures in OpenSMU, which knows only the 17-inch iMac G5's, thermal model 2 ([OpenSMU](opensmu.md), [Heat](../system/heat.md));
- drivers for its own chips, such as its Ethernet, disk controller and sound codec, each open, closed, or to be written, as [hardware/powermac12-1.md](https://github.com/nyg/PowerDarwin/blob/master/hardware/powermac12-1.md) maps them for the iMac.

For temperatures, Tiger's AppleMacRISC4PE 186.3.1 publishes, under the APSL, thermal profiles for `PowerMac8,1`, `PowerMac9,1`, `PowerMac11,2`, `PowerMac12,1` and the PowerBook G4, and platform plug-ins for `PowerMac7,2`, `PowerMac11,2`, `PowerMac12,1`, `RackMac3,1` and the PowerBook G4; whether OpenSMU's zones can be built from them is not checked. They also open a path to Apple's own fan control: if OpenSMU published the SMU's SDB partitions as `sdb-partition-*` properties and `AppleSMUDevice` nubs for the fans and sensors, as AppleSMU does, Tiger's IOPlatformPluginFamily and its `SMU_Neo2` and `PowerMac12_1` plug-ins could be built for Leopard and run in place of OpenSMU's zones. Not tried.

### Starting from a USB key

On the iMac, a USB key that holds the image starts only from Open Firmware's prompt, with `boot ud:2,\\:tbxi`: the Startup Manager does not list it, and bless cannot name it ([Booting](../system/booting.md)). Whether `boot-device` set to that path makes the key the startup disk is not tried, nor is a key on any other Mac.

### QEMU's OHCI controller

QEMU's OHCI USB model stops about 90 seconds after boot under our drivers, so USB disks there go on its EHCI controller ([Disks, CDs and file systems](../system/disks.md)). Finding which guest access stops it, and reporting it to QEMU, would let USB disks use QEMU's default controller.

## The userland

### More of Leopard's commands

Leopard's base system holds commands that the image lacks. Most come from projects of the 9L30 build list that are not built. Among them:

- directory services and code signing: `dscl`, `dscacheutil` and `dseditgroup` (DSTools 112.1), `codesign` (security_systemkeychain 33578);
- file systems: `mount_smbfs` (smb 348.7), `mount_webdav` (webdavfs 252.8);
- the network: `pppd` (ppp 314.0.2), `ldapsearch` and `slapd` (OpenLDAP 110), `snmpget` and `snmpd` (net_snmp 121), and the AppleTalk tools (at_cmds 54);
- the web: `php` (apache_mod_php 44.2);
- other tools: `emacs` (emacs 70.1), `svn` (subversion 16).

security_systemkeychain's `codesign`, `csreq` and `systemkeychain` build and match Leopard's, each built alone, but its default target also builds `tokenadmin`, written in Objective-C on the closed Foundation and SecurityFoundation, so the project is not built.

Some come from projects that are built, but on no image: `mount_ntfs` (ntfs 52) and `httpd` (apache 731.0.3), with 87 more projects that [manifest/build-order-rest](https://github.com/nyg/PowerDarwin/blob/master/manifest/build-order-rest) builds ([darwinbuild and the build machine](../method/darwinbuild.md#the-projects-on-no-image)).

Others come from projects that are built without them: `racoon` and `setkey`, as ipsec is built for its library alone ([D63](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d63)), and `dns-sd` with the `mDNSResponder` daemon, since mDNSResponder is built for its library alone ([D11](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d11)). `arch` and `machine` need the closed Foundation ([D43](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d43)), and SystemStarter the closed CoreFoundation ([D21](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d21)). autofs is built without `mount_url`, which needs the closed URLMount framework ([D157](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d157)). [Everyday commands](../system/commands.md) and [Mail, printing, NFS and FTP](../system/mail-printing-nfs.md) list the commands that are built.

### HTTPS to current sites

The image's `curl`, on OpenSSL 0.9.7l as Leopard's is, speaks TLS 1.0 at most and checks no certificate signed with SHA-256, so current sites refuse it, as they refuse Leopard's; they need TLS 1.2, which no project of the 9L30 build list has ([Everyday commands](../system/commands.md)).

### Compilers and languages

These are open in [Compilers, Perl, Python and Ruby](../system/compilers-and-languages.md):

- DTrace. The probes of Perl and Python compile to nothing through a stand-in `dtrace` in the build environment ([D97](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d97)), and Ruby's through a patched header ([D103](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d103)), as Libc's and DirectoryService's do ([D12](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d12), [D75](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d75)). dtrace-48.1 is published, but its library needs the closed Foundation and Symbolication even when built from it, in `libdtrace/dt_ld.m` and `dt_pid_apple.m`; tracing on the image would take a library without them.
- Python's 36 Carbon modules, its Build Applet and its Python Launcher, which need the closed Carbon and ApplicationServices ([D102](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d102)), and `_tkinter`, since Tk needs the closed Aqua frameworks ([D71](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d71)).
- `.dSYM` bundles: the image's `dsymutil` is a script that does nothing, since Apple's is closed ([D112](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d112)).
- CarbonHeaders at Leopard's version: the image has 18.1's, of Mac OS X 10.6 ([D111](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d111)), and would take 9L30's if its source appeared.
- A test in QEMU of the compiler, the languages and Samba, which were proved in a chroot and on the iMac only.

### Samba

SPNEGO is off: `smb.conf` turns it off because Samba 3.0.25b's `spnego_parse_auth` rejects the `mechListMIC` field that the current Mac's client sends ([D113](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d113)). The byte-range locks of the `darwin_streams` module need the closed `ByteRangeLocking.framework` ([D108](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d108)). File sharing cannot be switched on from a preference pane: on Leopard the closed Sharing pane writes the file that `synchronize-preferences` reads, and that tool no longer posts its change notices ([D109](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d109), D113), so the image's `smb.conf` and `smbd.plist` are written by `make-test-image` instead. Samba 3.0.25b speaks SMB1 only ([Samba](../system/samba.md)).

None of the rows in these two items is `deferred`: what they turn off waits for closed code, not for an open project.

### OpenDirectory's Objective-C classes

OpenDirectory, Leopard's interface to directory services, is built without its Objective-C part. Its C part, CFOpenDirectory, includes a private header of Apple's closed CoreFoundation for the calls it would hand to Foundation's objects; a stand-in gives those calls the forms that CF-Lite itself gives them without Objective-C ([D126](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d126)), and the framework leaves out its Objective-C classes, which need the closed Foundation ([D127](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d127)). With the C part, `passwd`, `chpass` and `pam_securityserver` are built ([D44](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d44), [D42](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d42)). The Objective-C classes would need an open Foundation ([Logins, accounts and passwords](../system/accounts.md)).

### Deferred features

A `deferred` deviation turns a feature off until the open project it needs is built. [D72](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d72) leaves out Cyrus SASL's MySQL plug-in, which needs MySQL's client library. MySQL 45 is built, but after the image's projects, among those that are on no image ([darwinbuild and the build machine](../method/darwinbuild.md#the-projects-on-no-image)); passwordserver_sasl would have to be built after it to have the plug-in ([Logins, accounts and passwords](../system/accounts.md)). The two other `deferred` rows, [D42](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d42) and [D44](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d44), turn `pam_securityserver`, `passwd` and `chpass` off only in the first builds of pam_modules and system_cmds, which come before OpenDirectory's in the build order; both are built again after it.

### Other closed parts

- ReportCrash, the crash reporter, whose absence launchd and configd log ([launchd, startup and the system log](../system/startup.md)).
- loginwindow, which registers the console user; `autodiskmount.plist` works around its absence for disks ([Disks, CDs and file systems](../system/disks.md)).

[What stays closed](what-stays-closed.md) lists them all.

## Beyond Darwin 9

### Darwin 10 for PowerPC

Mac OS X 10.6 dropped PowerPC, though Darwin 10's kernel source still has it. Others have started on it: macos-powerpc's darwinbuild has a `Darwin10` branch that adds PowerPC to the `10A432` build list, and the Snow Leopard group on MacRumors built `10A432`'s kernel, `xnu-1456.1.26`, for PowerPC from source ([the history](../background/history.md)). This project could serve as a base: its method and rules, its deviations as a list of what to expect, its open drivers, and Panther's stand-ins. It would take a Darwin 10 build list with PowerPC, a toolchain for it, and every deviation checked again.

## A map of the open items

```mermaid
mindmap
  root((Open items))
    Drivers and devices
      FireWire disks, isochronous transfers
      Bluetooth pairing
      Wi-Fi roaming, WPA3, calibration
      sleep
      graphics acceleration
      an X server for the screen
      audio CDs, DVDs, UDF
      line input, DSP, CoreAudio
      unpublished sources
    Machines
      other PowerPC Macs
      USB key as startup disk
      QEMU's OHCI
    Userland
      dscl, codesign, smbfs and more
      HTTPS with TLS 1.2
      DTrace, Python's Carbon modules
      Samba's SPNEGO
      OpenDirectory's Objective-C classes
      MySQL for SASL
      ReportCrash, loginwindow
    Beyond Darwin 9
      Darwin 10 for PowerPC
```

## Where to look

- [OpenBCM43](openbcm43.md): the Wi-Fi driver, and what it does not do.
- README.md: "Features", which ends with what does not work yet, among it the commands still missing.
- DEVIATIONS.md: the `deferred` rows [D42](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d42), [D44](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d44) and [D72](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d72), the `closed-*` rows, among them [D126](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d126) and [D127](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d127) for OpenDirectory, [D40](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d40), [D81](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d81), [D85](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d85), [D94](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d94), [D95](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d95), [D102](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d102), [D103](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d103), [D108](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d108), [D109](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d109), [D111](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d111), [D112](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d112) and [D113](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d113), and [D39](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d39), a `bug` row, for AppleMacRISC4PE's register values.
- [hardware/powermac12-1.md](https://github.com/nyg/PowerDarwin/blob/master/hardware/powermac12-1.md): the closed drivers of the iMac G5.
- [RESOURCES.md](https://github.com/nyg/PowerDarwin/blob/master/RESOURCES.md): FreeBSD's `fwohci.c`, macos-powerpc's darwinbuild, the Snow Leopard kernel for PowerPC.
- In IOFireWireFamily-349.4.0: `IOFireWireFamily.kmodproj/IOFireWireLink.h`.
- In AppleMacRISC4PE-186.3.1: `IOPlatformPlugins/` and `ThermalProfiles/`, for Tiger's plug-ins and profiles.
- [What stays closed, and why](what-stays-closed.md).
