# Mail, printing, NFS and FTP

## What you will learn

- How Postfix delivers the mail that `mail` sends, and how fetchmail and procmail fetch and file mail from another server.
- How CUPS takes print jobs, and which of Leopard's ways to reach a printer the image has.
- How NFS shares and mounts folders, and how the automounter mounts them on demand under `/net`.
- Why portmap runs without its sandbox, why cups builds another target than its build list names, and why procmail is built after Postfix.
- How each program compares with Leopard's binary.

## What works

The image delivers mail locally, prints, shares folders over NFS and mounts them, and serves FTP, with the programs Leopard has for each: Postfix 2.4.3, with `sendmail`; fetchmail and procmail; CUPS 1.3.10, with `lp`, `lpr` and `lpstat`; NFS's server and client, with portmap; the automounter; and the FTP server of tnftpd. Each is started by launchd as on Leopard, most only when first needed, and the FTP server is off, as on Leopard.

In QEMU's `mac99`, each did a real task, and each program has the same instructions as Leopard's but where a cause is known ([How it is proved](#how-it-is-proved)). They were not tested on an iMac G5 (`PowerMac12,1`).

## Mail

| Command | Project | Upstream |
|---|---|---|
| `sendmail`, `postfix`, `postconf`, `postqueue`, `mailq`, `newaliases` and the rest | postfix 174.2 | Postfix 2.4.3 |
| `fetchmail` | fetchmail 30 | fetchmail 6.3.8 |
| `procmail`, `formail`, `lockfile`, `mailstat` | procmail 11 | procmail 3.22 |

`mail` ([Everyday commands](commands.md#the-network)) hands each message it sends to `/usr/sbin/sendmail`, Postfix's, which drops it into `/var/spool/postfix/maildrop`. launchd watches that folder and starts Postfix's `master` when a file lands in it, with `-e 60`, so that it ends a minute after it has nothing left to do. `master` starts the daemons in `/usr/libexec/postfix` as it needs them: `pickup` takes the message from the folder, `cleanup` completes its headers, `qmgr` queues it, and `local` writes it into the mailbox of its user in `/var/mail`. Postfix runs as the user `_postfix` and the group `_postdrop`, which DirectoryService's local directory holds, as on Leopard. Its configuration, `/etc/postfix/main.cf`, has the settings of Leopard's: Postfix listens on the machine's own address only, delivers mail for the machine's own users, and sends the rest by SMTP to the servers that DNS names.

fetchmail fetches mail from a POP3 or IMAP server and hands each message on, by SMTP to the machine's own Postfix or to a program, such as procmail, given with `--mda`. procmail files the messages it is given by the rules of a `.procmailrc`, and forwards those that a rule sends to another address through `/usr/sbin/sendmail` ([below](#procmail-after-postfix-d159)). `formail` rewrites and splits mailboxes, and `mailstat` sums up procmail's log.

## Printing

| Command | Project | Upstream |
|---|---|---|
| `lp`, `lpr`, `lpq`, `lprm`, `lpstat`, `cancel`, `lpoptions` | cups 136.18 | CUPS 1.3.10 |
| `cupsd`, `lpadmin`, `lpinfo`, `accept`, `reject` and the rest | cups 136.18 | CUPS 1.3.10 |

`cupsd` is the print server. launchd starts it when a program opens its socket, `/private/var/run/cupsd`, or the port of IPP, 631, on the machine's own addresses, and keeps it running while its file `/private/var/spool/cups/cache/org.cups.cupsd` exists. `lpadmin` adds a printer, given by a URI whose scheme names the backend that reaches it: `socket://` for a printer on the network that takes raw data on a port, `ipp://`, `lpd://` and `http://` for the protocols of those names, `usb://` for a printer attached to the Mac, and `pap://` for AppleTalk. The filters of CUPS turn text, PostScript and other formats into what the printer takes, and `enscript` turns text into PostScript ([Everyday commands](commands.md#text-and-files)).

At boot, launchd logs `Unknown key: SHAuthorizationRight` for cupsd's job, a key that Apple's file names and launchd does not know, as for those of ntpd and sshd, and as on Leopard ([launchd, startup and the system log](startup.md#what-is-left-in-the-system-log)).

Leopard's `/usr/libexec/cups/backend` also holds `mdns`, `bluetooth`, `fax`, `smb`, `riousbprint` and backends for Epson and HP printers, which cups's source does not build. The image's holds one that Leopard's does not, `serial`, for a printer on a serial port: cups's Makefile installs it, and none of Leopard's packages holds it.

## NFS and the automounter

| Command | Project | Upstream |
|---|---|---|
| `nfsd`, `mount_nfs`, `showmount`, `nfsstat`, `rpc.lockd`, `rpc.statd`, `rpc.rquotad`, `nfsiod` | NFS 25.2 | |
| `portmap`, `pmap_dump`, `pmap_set` | portmap 26 | FreeBSD's portmap |
| `automount`, `automountd`, `autofsd` and `autofs.kext` | autofs 109.8 | |

NFS shares folders between Unix machines. `/etc/exports` lists the folders the machine shares and with whom; launchd runs `nfsd` while that file exists, and `nfsd` serves them and answers, as RPC's `mountd`, the requests to mount them. `mount_nfs` mounts a folder that another machine shares, `showmount -e` lists what a server shares, and `nfsstat` counts the calls. `rpc.lockd` and `rpc.statd` lock files across machines. The NFS client and server themselves are in the kernel.

NFS's services find one another through portmap, which maps each RPC program to the port it listens on. launchd starts portmap when a program first asks for it, by its socket `/var/run/portmap.socket` ([below](#portmap-without-sandbox-exec-d158)).

The automounter mounts a file system when a program first looks inside the folder where it belongs. At boot, launchd starts `autofsd`, which runs `automount` to set up the maps of `/etc/auto_master`, the same file as Leopard's: `/net`, where `/net/<host>/<path>` mounts what `<host>` shares over NFS, `/home`, from `auto_home`, and the maps that the directory service gives. `autofs.kext` catches the first look into one of these folders and asks `automountd`, which launchd starts on demand, to mount it.

## FTP

`/usr/libexec/ftpd` is tnftpd 20061217, the FTP server of lukemftpd 33. launchd runs it for each connection to port 21 once its job, `ftp.plist`, is loaded; the job is off, as on Leopard, until `launchctl load -w` loads it. `ftpd` checks passwords through PAM.

## How it is built

- lukemftpd 33, portmap 26, NFS 25.2, fetchmail 30 and postfix 174.2 built at the first try, in 3 seconds for portmap to 2 minutes 25 seconds for postfix. portmap's launchd job needs D158 to start it (below).
- procmail 11 is built after postfix, whose Root its build needs (D159), in a minute.
- cups 136.18 needs D154 for its build to start, and then built in 5 minutes.
- autofs 109.8 builds without `mount_url` (D157), in 27 seconds.

## What differs from Apple's

### cups's target (D154)

The build list gives cups the target `installfat`, and darwinbuild runs `make installfat`, which stops at once:

```text
make: *** No rule to make target `installfat'.  Stop.
```

cups 136.18's Makefile has no such target. [D154](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d154) gives cups the target `install` in the entry of `manifest/plists/9J61.plist`, the build list from which 9L30 takes cups's version; the build list changes and the source does not.

### portmap without `sandbox-exec` (D158)

Apple's launchd job for portmap runs it through `/usr/bin/sandbox-exec`, which confines it with the sandbox profile `/usr/share/sandbox/portmap.sb`. `sandbox-exec` is closed, and the image's sandbox library is a stub that sandboxes nothing ([D13](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d13)). Without [D158](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d158), launchd tries to start portmap every ten seconds and fails each time:

```text
com.apple.launchd[1] (com.apple.portmap[467]): posix_spawnp("/usr/bin/sandbox-exec", ...): No such file or directory
```

and NFS cannot mount: `mount_nfs` waits, then stops with `Cannot MNT RPC: RPC: Port mapper failure - RPC: Timed out`. D158 patches the job to run `/usr/sbin/portmap` itself, unconfined, as the image's other daemons are. portmap's Makefile copies the job file as it is, with no setting to change it, so a patch of that file is rule 2's smallest fix ([The rules](../method/rules.md#rule-2-the-smallest-fix-in-this-order)). BIND's `named` has the same kind of job and is off ([What is missing](#what-is-missing)).

### autofs without `mount_url` (D157)

`mount_url` mounts a file system given by a URL, such as `afp://` or `smb://`, through the closed URLMount framework, whose header the build lacks:

```text
mount_url.c:28:31: error: URLMount/URLMount.h: No such file or directory
```

[D157](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d157) takes it out of autofs's aggregate target: no build setting leaves `mount_url` out, so that patch is rule 2's smallest fix. `automountd` runs `/usr/libexec/mount_url` for the map entries of type `url`, which then fail; NFS entries and the `/net` map work.

### procmail after Postfix (D159)

procmail's build runs its own configuration script, which looks for `sendmail` and compiles its path in, as the program through which procmail forwards mail. Its entry in the build list does not name postfix, so the build environment has no `sendmail`, and procmail is built with `#define SENDMAIL ""`: it builds without an error, and cannot forward mail. [D159](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d159) adds postfix to the entry's build dependencies, and procmail is built after postfix, so darwinbuild installs our Postfix Root and procmail finds `/usr/sbin/sendmail`, as Leopard's does. As with tcpdump's libpcap ([D151](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d151)), the build list changes and the source does not, rule 2's first choice.

## How it is proved

### Against Leopard's binaries

The programs of these projects were compared with Leopard 10.5.8's, function by function, by the disassembly and the strings of each `ppc` slice ([How testing is done](../method/testing.md#comparing-with-leopards-binaries), [Binaries compared with Leopard's](../reference/binaries.md)). Ours are PowerPC only, where Apple's also carry `i386` ([D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115)).

- The eight programs of NFS, `fetchmail`, `formail`, `lockfile`, the twelve commands of Postfix, `sendmail` and `postconf` among them, 18 of its 29 daemons, `master` and `pickup` among them, `automountd`, `autofsd`, `pmap_dump`, `pmap_set`, `libcups.2.dylib`, `libcupsimage.2.dylib` and all of CUPS's other programs but `cupsd` and the `ipp` backend have the same instructions and strings as Leopard's.
- `procmail`, `ftpd` and `portmap` have the same instructions and strings as Leopard's but in one call each, to `strtod$UNIX2003` in `procmail` and to `daemon$1050` in the other two, where Leopard's own, of 10.5.0, call `strtod` and `daemon`, as for `awk` and `cron` ([Everyday commands](commands.md#against-leopards-binaries)).
- The `ipp` backend and `automount` have the same instructions and strings, at other addresses.
- The eleven other daemons of Postfix, `local` and `smtp` among them, have the same instructions but in one function, `log_adhoc`, which keeps its values in other registers.
- `cupsd` lacks Leopard's path `/usr/bin/php` and the code that runs the PHP pages of its web interface with it: CUPS's `configure` compiles that in when it finds `php`, which comes from apache_mod_php, a project not built.
- `autofs.kext` has the same strings, and the same functions but for one, `auto_perform_actions`, whose stack frame is 16 bytes smaller, with three instructions fewer, in another order. Five others differ only in the numbers that gcc appends to the names of their static variables.

### In QEMU

On a test image that `check-image` found built but for `make-test-image`'s own files, with an account made by `configure-image`, and with servers on the current Mac:

- `mail -s` sent a message to the account's own user; launchd started Postfix's `master`, and `local` delivered it into `/var/mail` (`status=sent (delivered to mailbox)`), where it appeared in the mailbox, and `mailq` found the queue empty; `postfix check` and `newaliases` ended with status 0;
- fetchmail fetched two messages from a POP3 server on the current Mac and handed each to procmail, which filed both in one folder;
- procmail filed a message whose subject a rule matched into one folder and another message into the default one, `formail` printed the subject of the second and `mailstat` summed up its log; a rule with `!` forwarded a third message through `sendmail`, and Postfix delivered it to the account's mailbox;
- `lpstat -r` found the scheduler running, `lpadmin` added a printer on `socket://` to a listener on the current Mac, and the job that `lp -o raw` sent it arrived with the MD5 of the file printed;
- portmap's job runs `/usr/sbin/portmap`, and launchd logged no error for it; with a folder in `/etc/exports`, `showmount -e` listed it, `mount_nfs` mounted it and a file read back through NFS, and `nfsstat` counted the calls; listing the folder's path under `/net/127.0.0.1` then made the automounter mount it there over NFS;
- with its job loaded, `ftpd` answered on port 21 with `220 localhost FTP server (tnftpd 20061217) ready.` and asked for a password.

## What is missing

- Sending mail to other machines was not tested.
- `mount_url` and the map entries of type `url`, which need the closed URLMount framework ([D157](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d157)).
- `nfsd` does not announce its shares on the network: it logs `DNSServiceRegister(_nfs._tcp) failed with -65563`, as the image has no mDNSResponder daemon ([What does not work yet](../synthesis/not-yet.md)).
- CUPS's PHP pages, and the backends of Leopard that come from closed projects, `mdns` and `bluetooth` among them.
- `named`, which Leopard's launchd job also runs through `sandbox-exec`, would need the same change as portmap's to start; it is off, as on Leopard.
- Mounting Windows shares with `mount_smbfs` and WebDAV with `mount_webdav`, whose projects are not built ([What does not work yet](../synthesis/not-yet.md)). Samba shares the Mac's folders with Windows ([Samba](samba.md)).

## Where to look

- DEVIATIONS.md: [D154](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d154), [D157](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d157) to [D159](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d159); [D13](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d13) and [D115](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d115), which they build on.
- [patches/portmap-26/](https://github.com/nyg/PowerDarwin/blob/master/patches/portmap-26/), [patches/autofs-109.8/](https://github.com/nyg/PowerDarwin/blob/master/patches/autofs-109.8/).
- [manifest/plists/9J61.plist](https://github.com/nyg/PowerDarwin/blob/master/manifest/plists/9J61.plist): cups's entry; [manifest/plists/9A581.plist](https://github.com/nyg/PowerDarwin/blob/master/manifest/plists/9A581.plist): procmail's.
- In postfix-174.2: `Postfix/conf/main.cf`. In autofs-109.8: `files/auto_master`, `automountd/autod_mount.c`. In portmap-26: `com.apple.portmap.plist`.
