# Heat: the fans and the GPU

## What you will learn

- Why an iMac G5 (`PowerMac12,1`) needs thermal control, and what runs its fans when no driver does.
- What Leopard runs for the fans, and the source Apple published for the same fans before Leopard.
- Which five sensors and three fans OpenSMU's fan loop uses, and where that loop is described.
- What clock gating and the L0s state of a PCI Express link are, and how OpenRadeonPM sets both on the iMac's ATI RV370, following X.Org's radeon driver.
- How Darwin 9 compares with Leopard, at idle and under load.

## What works

On the iMac, OpenSMU drives the three fans from five temperature sensors. At idle the fans run at their lowest speeds and the iMac is quiet; the CPU fan speeds up once the processor passes 65 °C. A sensor that is missing, unreadable or too hot sends every fan to full speed. `ioreg -c OpenSMU` shows every sensor's temperature and every fan's speed.

OpenRadeonPM sets the GPU's idle power state once, at boot: it lets the GPU stop its idle clocks and puts its PCI Express link into L0s while it has nothing to send. At idle, the GPU then settles 5.8 °C and the north bridge 7.7 °C cooler than under Leopard. The screen stays with the firmware's display driver.

QEMU's `mac99` has no SMU, no fans and no ATI GPU. OpenRadeonPM's personality is catalogued there, and the kext does not load.

## Heat, sensors and fans

### Thermal control

The iMac holds its processor, graphics chip, disk and optical drive behind the screen, in one case, with three fans. The device tree names them by where they sit: `CPU Fan`, `HDD Fan` and `ODD Fan`, the last for the optical disc drive. A fan that turns faster cools better and is louder, so thermal control reads the temperatures and runs each fan as slowly as they allow.

### The SMU's own control

The fans belong to the SMU, the system management unit ([PowerPC Macs](../background/powerpc-macs.md#power-controllers-the-pmu-and-the-smu)): the small processor on the logic board that also keeps the clock and switches the power ([The clock, restart and power-off](clock-and-power.md)). A driver tells the SMU how fast to turn each fan. When no driver does, the SMU's firmware runs them by its own rules, which are loud. On the image, that driver is OpenSMU.

### What Leopard does

On Leopard, AppleSMU talks to the SMU, and a platform plug-in, `PowerMac12_1_PlatformPlugin` with `SMU_Neo2_PlatformPlugin` in `IOPlatformPluginFamily`, decides the fans' speeds. It reads the disk, optical drive, GPU and north bridge through `IOI2CLM7x` and `IOI2CMaxim6690`, Apple's open drivers for those chips in AppleHWSensor. AppleSMU and Leopard's plug-ins, version 3.4.0, are closed. The `PlatformPlugin-README` in Leopard's AppleMacRISC4PE says that the plug-ins moved out of that project in November 2005, to a project of their own, which is not among Apple's published sources.

The versions before that are published. AppleMacRISC4PE 180.0.34, 185.0.0 and 186.3.1, older than Leopard's first version, 202.0.9, hold this iMac's plug-in, `PowerMac12_1PlatformPlugin`, and its thermal profile, `PowerMac12_1_ThermalProfile` 1.8.6f1, under the APSL. Linux's driver for this model, `windfarm_pm121.c`, says it uses the values of those files. The profile tells the plug-in, for each of two models, the 17-inch and the 20-inch iMac G5, which sensor drives which fan, and how:

- Each fan follows a control loop that speeds the fan up while its sensor is above a target temperature, and slows it down below. The targets are 55 °C for the disk, 50 °C for the optical drive, 85 °C for the north bridge, and for the GPU 90 °C on the 17-inch model and 80 °C on the 20-inch. The CPU's loop aims at the processor's highest allowed temperature, `cpu-tmax`, less a margin, `input-target-delta`, both from the SMU's own data: Leopard's IORegistry shows 85 °C and 5 °C on the iMac, so its target is 80 °C.
- On the 17-inch model, the disk and the GPU drive the HDD fan, the optical drive and the north bridge the ODD fan, and the CPU the CPU fan. The CPU fan's target also never falls more than 500 rpm below the ODD fan's, a rule the profile calls a rubber band. The 20-inch model pairs the GPU with the CPU fan and the north bridge with the HDD fan, and keeps the ODD fan no more than 500 rpm below the HDD fan in the same way.
- Every fan's lowest speed rises with the power the processor draws: on the 17-inch model, by about 30, 24 and 39 rpm for each watt above 10 W, for the ODD, HDD and CPU fans.

### Five sensors

- The CPU diode, a diode on the processor chip whose voltage changes with its temperature. The SMU's ADC, its analog-to-digital converter, turns the voltage into a number, and a slope and an offset that the SMU keeps in its own data turn the number into degrees.
- The disk and the optical drive, each measured by an LM75, a small temperature-sensor chip.
- The GPU and the north bridge, the U4, each measured by a MAX6690, a chip of the same kind.

The four chips sit on an I²C bus of the U4. I²C is a slow bus of two wires, a clock and a data line, on which a controller reads and writes small chips by their address ([Hardware and boot basics](../background/hardware-basics.md)). Our IOI2CFamily drives the U4's I²C controller, through its `IOI2CControllerPPC`.

The device tree describes all five, as nodes of type `temp-sensor` with a `location` such as `CPU T-Diode` or `HD Temp`, and the three fans, under the `smu` node, with each fan's register in the SMU and its minimum and maximum speed. `ioreg -c OpenSMU` prints the driver's entry, with every sensor's temperature and every fan's target and current speed.

### OpenSMU's fan loop

OpenSMU, our driver for the SMU ([D81](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d81)), takes no code from Apple's plug-in or profile. Its zones are simpler than Apple's loops, and are built around the profile's numbers. It drives the fans only on a `PowerMac12,1` of thermal model 2, the 17-inch model, and only once it has read the CPU diode's calibration from the SMU; otherwise it leaves them to the SMU's firmware.

Every 2 seconds it reads the five sensors and sets each fan's speed. A zone ties one sensor to one fan, with two temperatures: below the lower one, the fan runs at its minimum speed; above the upper one, at its maximum; in between, at a speed in proportion. The pairs are the 17-inch profile's. The CPU's zone runs from 65 to 80 °C, and the north bridge's from 85 to 95 °C. A fan runs at the highest speed its zones ask for, and the rubber band keeps the CPU fan no more than 500 rpm below the ODD fan. A sensor that is missing, unreadable, or 5 °C above its zone sends every fan to full speed. [OpenSMU](../synthesis/opensmu.md) describes the loop: its checks at start, its zones, its fail-safe and how it reads each sensor.

## The GPU at idle

### The GPU and its screen

The iMac's GPU is an ATI RV370 with 128 MB of memory, `pci1002,5b62` in the device tree, whose node `ATY,Aphrodite2Parent` sits on the U4's PCI Express port (`pci@0,f0000000`, `u4-pcie`), with all 16 lanes at 2.5 GT/s. On Leopard a closed driver, `ATIRadeon9700`, runs it. The image has no such driver. Its screen comes from the display driver that the GPU's firmware brings along, an NDRV named `ATY,Aphrodite2`, which IONDRVSupport runs ([Drivers](drivers.md#the-imacs-own-drivers)): it sets the screen up and lets the kernel draw the console into the GPU's memory, and does nothing else.

### Clock gating

Each block of a chip, such as the 3D engine or the memory controller, runs from a clock. A clock that keeps ticking costs power even when its block has nothing to do. Clock gating stops a block's clock while the block is idle and starts it again when work arrives, with no change that software can see.

An RV370 does this by itself, block by block, unless a block is forced on. Its clock settings live in its PLL registers, the registers of the circuits that make its clocks, which a driver reaches through two of its memory-mapped registers: it writes a register's index to `CLOCK_CNTL_INDEX` and reads or writes the value through `CLOCK_CNTL_DATA`. At boot the engine runs at 400 MHz and the memory at 300 MHz, the values of the firmware's `ATY,SCLK` and `ATY,MCLK` properties. A test kext, which read these registers and was built on the image with its own compiler, showed what the firmware leaves when the kernel starts:

| PLL register | Index | Firmware's value | What it leaves forced on |
|---|---|---|---|
| `SCLK_CNTL2` | `0x1e` | `0x0008fc00` | the 3D engine's TCL, GA and CBA blocks |
| `SCLK_MORE_CNTL` | `0x35` | `0x0000073f` | the display registers and two memory-controller clients |
| `VCLK_ECP_CNTL` | `0x08` | `0x00000003` | the pixel clock |
| `PIXCLKS_CNTL` | `0x2d` | `0x771ebc80` | some display clocks |
| `MCLK_MISC` | `0x1f` | `0x00003000` | the clocks of the memory controller and of its I/O, which never stop |
| `MCLK_CNTL` | `0x12` | `0x001f1212` | the memory clocks `YCLKA`, `YCLKB` and the memory controller |

`SCLK_CNTL`, which covers the other engine blocks, forces none of them: those already stop when idle.

X.Org's radeon driver, xf86-video-ati, sets these registers in `LegacySetClockGating`, in `src/radeon_pm.c` under the MIT licence. Its branch for the RV350 and later, which includes the RV370, clears the force bits of the 3D blocks, the display registers and the memory controller, lets the pixel and memory clocks stop, and keeps the memory clocks `MCLKA` and `MCLKB` running. X.Org runs it only on Mobility chips, the laptop versions, and only when the user asks for it; Linux's `radeonfb` also switches dynamic clocks on by default only on Mobility chips, and leaves desktop chips as their firmware set them. The iMac's RV370 is a desktop part, so neither would gate it.

### PCI Express link states

A PCI Express link is a set of serial lanes, each a pair of signals, one each way, whose transmitters keep sending even with no data to send. ASPM, Active State Power Management, lets each end of a link put its transmitter into a low-power state when it has nothing to send: L0s, left within a fraction of a microsecond, or the deeper L1. Each end advertises what it supports in its Link Capabilities register, and software turns it on in its Link Control register, at offset `0x10` of its PCI Express capability.

Both ends of the GPU's link, the U4's port and the GPU, advertise L0s and L1. The firmware leaves both off: Link Control `0x0008` on the U4's port and `0x0000` on the GPU. IOPCIFamily 110 reads that setting when it starts, publishes it as `IOPCIExpressASPMDefault` (0 here), and only ever puts it back, never sets more.

## OpenRadeonPM

[replacements/OpenRadeonPM/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenRadeonPM/) is a new kext, under the MIT licence ([D117](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d117)). It drives nothing on the screen: it sets the GPU's idle power state once, at boot, and stays loaded with nothing more to do.

### Matching

Its personality matches an `IOPCIDevice` with `IOPCIMatch` `0x5b621002`, in a match category of its own, so it leaves the GPU's nub to any other driver that matches it. In `start` it goes on only on a `PowerMac12,1`, the one machine it was tested on, and only if the boot argument `openradeonpm` is not 0.

### What it sets

`start` maps the GPU's registers, waits until its engine is idle (`RBBM_STATUS` bit 31 clear), then runs the RV350 branch of `LegacySetClockGating`, register by register in X.Org's order, with the same bits. The firmware's display driver also uses `CLOCK_CNTL_INDEX`, so the sequence runs with interrupts off and puts the index back when it ends. After it, the six registers above read:

| PLL register | Firmware's value | OpenRadeonPM's value |
|---|---|---|
| `SCLK_CNTL2` | `0x0008fc00` | `0x00081c00` |
| `SCLK_MORE_CNTL` | `0x0000073f` | `0x0000003f` |
| `VCLK_ECP_CNTL` | `0x00000003` | `0x000000c3` |
| `PIXCLKS_CNTL` | `0x771ebc80` | `0x771ffec0` |
| `MCLK_MISC` | `0x00003000` | `0x0000f000` |
| `MCLK_CNTL` | `0x001f1212` | `0x00031212` |

It then sets L0s in Link Control on both ends of the link, the U4's port first, if both advertise it. The engine and memory clocks keep their speeds, and L1 stays off.

It publishes `DynamicClocks` and `LinkL0s` in the IORegistry and logs one line:

```text
OpenRadeonPM: dynamic clocks on, PCIe L0s on
```

`openradeonpm=1` keeps the clock gating and leaves L0s off; `openradeonpm=0` leaves the GPU as the firmware set it.

## How it is built

- OpenSMU's fan loop is [FanControl.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenSMU/FanControl.cpp), part of OpenSMU, whose build [OpenSMU](../synthesis/opensmu.md) describes.
- IOKitTools 76 gives the image `ioreg` and two smaller tools. It builds in 10 seconds.
- OpenRadeonPM's order of steps and its bits come from xf86-video-ati 6.14.6's `radeon_pm.c`, and the registers' offsets and bits from its `radeon_reg.h`; both notices are in [replacements/OpenRadeonPM/LICENSE](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenRadeonPM/LICENSE). The rest, about 270 lines of C++ and C with its Makefile and `Info.plist`, is new code.
- darwinbuild builds OpenRadeonPM from a Makefile like OpenSMU's, with IOPCIFamily's and xnu's headers ([manifest/plists/9A581.plist](https://github.com/nyg/PowerDarwin/blob/master/manifest/plists/9A581.plist)), from its own line in [manifest/build-order](https://github.com/nyg/PowerDarwin/blob/master/manifest/build-order). `make-test-image` puts it in the image's `Extensions` with the other kexts of `kext_projects`.

## What differs from Apple's

### D117: OpenRadeonPM in place of `ATIRadeon9700`'s idle settings

On Leopard, the closed `ATIRadeon9700` runs the iMac's GPU. The image has no driver for it, so the GPU keeps what its firmware leaves: the 3D blocks, the display registers, the memory controller and the pixel clocks forced on ([Clock gating](#clock-gating)), and both ends of its link with L0s off ([PCI Express link states](#pci-express-link-states)). At idle, without OpenRadeonPM, the GPU settles at 82.4 °C, against 79.5 °C under Leopard the same afternoon ([Against Leopard, in steady state](#gpu-against-leopard-in-steady-state)).

Rule 2 asks for Apple's own code first. No Darwin release publishes code for an ATI GPU's power. IOGraphics 16 to 42 publish `IOATINDRV`, the ATI part of IONDRVSupport, but it only finds the GPU's memory, its startup mode and its cursor; from IOGraphics 43.2 on, it is left out of the source. `ATIRadeon9700` is closed, so rule 2's last clause applies: the project writes a replacement, for the idle settings alone. [OpenRadeonPM](#openradeonpm) ([D117](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d117)) sets them once at boot and drives nothing on the screen, which stays with the firmware's display driver. For the clocks it runs X.Org's RV350 branch of `LegacySetClockGating`, with the same bits, which neither X.Org nor Linux would run on the iMac's desktop RV370; for the link it sets L0s, which IOPCIFamily 110 never sets.

### Smaller ones

- [D81](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d81): OpenSMU stands in for the closed AppleSMU, and its fan loop for Leopard's closed platform plug-ins, whose own project is not published ([OpenSMU](../synthesis/opensmu.md)).

## How it is proved

QEMU has no SMU and no fans to drive, so the fans were tested on the iMac only. On the image, the sensors and fans were read through `ioreg -c OpenSMU`; on Leopard, from its platform plug-in's entries in the IORegistry.

### Fans: at idle, against Leopard

These tests ran an earlier version of the zones, in which the optical drive's and the north bridge's zones also drove the CPU fan, without the rubber band or the thermal-model check, on an image without OpenRadeonPM. Leopard was measured the same day, idle 16 minutes after boot, with the air coming into the iMac at 25 °C. Darwin 9 was read at the same time after boot.

| At idle, 16 minutes after boot | Leopard | Darwin 9 |
|---|---|---|
| CPU fan | 1201 rpm, target about 1310 | 1200 rpm |
| HDD fan | 1202 rpm, target about 1265 | 1200 rpm |
| ODD fan | 1000 rpm, target about 1080 | 1000 rpm |

Leopard's speeds are what its plug-in reports; Darwin 9's are read back from the SMU, within 5 rpm of what OpenSMU set. Heard at the machine, the iMac was quiet, where the SMU's own control is loud.

### Fans: under load

The load test ran the same earlier version of the zones. In that version, after 30 minutes at idle, the north bridge held at 85.1 to 85.4 °C, just inside its zone, which starts at 85 °C, and lifted the two fans it drove just above their minimum: the ODD fan to 1050 to 1160 rpm and the CPU fan to 1240 to 1330 rpm, within about 80 rpm of Leopard's idle targets.

Two `yes > /dev/null`, which keep the iMac's one processor busy, ran for 6 minutes on Darwin 9, and the same load ran on Leopard:

| Under two `yes` | Leopard | Darwin 9 |
|---|---|---|
| CPU | 66.6 °C | 68.7 °C, from 54 |
| CPU fan | target 1871 rpm | 2040 rpm, from 1330 |
| HDD fan | target 1613 rpm | not recorded |
| ODD fan | target 1516 rpm | 1000 rpm |

On Darwin 9, the CPU's zone sped up the CPU fan, which also cooled the north bridge to 83.4 °C, below its zone, so the ODD fan returned to its minimum. When the load stopped, the CPU fell to 57 °C and the CPU fan returned to 1200 rpm. No sensor read failed and no fan ran at full speed.

### Fans: the zones as they are

The version on the image, with the rubber band and the thermal-model check, was booted twice on the iMac, in an image without OpenRadeonPM. In both boots, OpenSMU logged thermal model 2, three fans and five zones, then `found the 5 zone sensors, the fans follow them`, and never fell back to full speed or to the SMU. About 10 and 12 minutes after boot, every sensor read below its zone, the north bridge at 82.8 °C, and the three fans ran at their minimum, read back within 2 rpm. Two `yes` for 2 minutes took the CPU to 60.7 °C, below the 65 °C where its zone starts, so the CPU fan stayed at 1200 rpm.

### GPU: the settings, live

The GPU's tests ran on the iMac in one afternoon, with the screen on, nothing else running, and the five sensors read every 30 seconds: through `ioreg -c OpenSMU` on the image, and through the platform plug-in's `IOHWSensors` on Leopard. On the image, the fans ran at their minimum speeds throughout. The room's temperature was not measured.

An image without OpenRadeonPM idled for 77 minutes and settled at 30 minutes: the GPU at 82.4 °C, the north bridge at 81.9, the CPU at 50.1, the disk at 43.0 and the optical drive at 42.5. The fans' tests above, taken on other days and at other times of day, read the north bridge warmer. Two test kexts then made the changes by hand, one after the other, each putting the firmware's values back when unloaded:

```mermaid
xychart-beta
    title "GPU (bars) and north bridge (line), °C, live test"
    x-axis ["firmware", "+ gating", "+ L0s", "both undone"]
    y-axis "°C" 70 --> 85
    bar [82.4, 76.9, 73.75, 81.25]
    line [81.9, 81.0, 76.0, 81.25]
```

| Live test | GPU | North bridge | Disk | CPU |
|---|---|---|---|---|
| firmware's settings, 30 to 77 minutes | 82.4 °C | 81.9 °C | 43.0 °C | 50.1 °C |
| clock gating, after 23 minutes | 76.9 °C | 81.0 °C | 42.5 °C | 49.7 °C |
| clock gating and L0s, after 20 more | 73.75 °C | 76.0 °C | 41.5 °C | 49.1 °C |
| both undone, after 15 minutes | 81.25 °C | 81.25 °C | 42.5 °C | 49.4 °C |

The clock gating cooled the GPU by 5.5 °C, most of it in the first five minutes; L0s cooled the north bridge by 5 °C and the GPU by 3 more. Undone, both temperatures climbed back to within about 1 °C of where they started, so the drops came from the settings, not from the room. SSH answered throughout and the display wrangler stayed at its usable state; nobody looked at the screen during the test.

### GPU: against Leopard, in steady state

Leopard was started on the same iMac the same afternoon, logged in to its desktop, with its display sleep and screen saver off for the test, and idled for 40 minutes. It settled at 30 minutes:

| Steady, at idle | Leopard | Darwin 9, firmware's settings | Darwin 9, clock gating | Darwin 9, gating and L0s |
|---|---|---|---|---|
| GPU | 79.5 °C | 82.4 °C | 76.9 °C | 73.75 °C |
| North bridge | 83.7 °C | 81.9 °C | 81.0 °C | 76.0 °C |
| CPU | 55.5 °C | 50.1 °C | 49.7 °C | 49.1 °C |
| Disk | 43.0 °C | 43.0 °C | 42.5 °C | 41.5 °C |
| Optical drive | 43.0 °C | 42.5 °C | 42.5 °C | 42.0 °C |

In steady state, the image without OpenRadeonPM was 2.9 °C warmer than Leopard on the GPU and 1.8 °C cooler on the north bridge. Leopard's CPU ran 5.4 °C warmer, with its window server and desktop running, and its platform plug-in asked for fans 68 to 111 rpm above their minimum, by its processor-power rule ([What Leopard does](#what-leopard-does)). Clock gating alone puts the image below Leopard on both chips; with L0s, the GPU is 5.75 °C and the north bridge 7.7 °C cooler than under Leopard, well below the north bridge's 85 °C zone.

### GPU: OpenRadeonPM from boot

The image with OpenRadeonPM was restored onto the iMac's `Darwin9` partition and booted the same afternoon, straight after Leopard's run. OpenRadeonPM logged its line 6 seconds after the kernel started, and the registers then held the values of the table in [What it sets](#what-it-sets), with L0s set on both ends. The image idled for 4 hours 20 minutes:

| With OpenRadeonPM | GPU | North bridge | CPU | Disk | Optical drive |
|---|---|---|---|---|---|
| 30 to 40 minutes after boot | 73.4 to 73.9 °C | 75.9 to 76.1 °C | 48.8 to 49.1 °C | 41.5 to 42.0 °C | 41.5 to 42.0 °C |
| 4 hours after boot | 72.9 °C | 75.4 °C | 48.4 °C | 41.0 °C | 41.0 °C |

At the same time after boot as Leopard's run, the GPU was 5.8 °C and the north bridge 7.7 °C cooler than under Leopard. The fans stayed at their minimum speeds throughout. `system.log` held only the lines that a clean boot leaves ([launchd, startup and the system log](startup.md#what-is-left-in-the-system-log)), and the Ethernet driver's `UniNEnet::restartReceiver` lines that the image logs without OpenRadeonPM too, and the display wrangler stayed at its usable state. `reboot` restarted the iMac into the image, whose kernel started 37 seconds later, and OpenRadeonPM set the same state again 3 seconds after that.

The image tested had an earlier build of OpenRadeonPM, which also cleared bit 24 of `SCLK_CNTL`, the RE block's force bit, which X.Org's branch leaves alone. The firmware leaves that bit clear, so both builds write the same values on the iMac; the build in the repo differs from the tested one by that mask alone, two more instructions, as a comparison of their disassembly shows.

In a further boot of the image the same day, with someone at the iMac, the console was readable, and Return gave a new `login:` prompt. The build in the repo, loaded by hand in place of the earlier one, set the same values. `shutdown -h now` switched the iMac off, and the power button started it again, with OpenRadeonPM on. A thin vertical line showed on the screen. It stayed when two test kexts put the GPU's clocks and its link back as the firmware left them, and it showed under Leopard too, so it does not come from OpenRadeonPM's settings. When it first appeared is not known.

### In QEMU

QEMU's `mac99` has no ATI GPU: its screen is `.Display_Video_QemuVGA`, a framebuffer that IONDRVSupport also drives. The same image, booted there to multi-user, catalogued 105 personalities, OpenRadeonPM's among them, one more than without it, and `kextstat` listed no OpenRadeonPM.

## What is missing

- No test has tripped the fail-safe: every sensor stayed readable and below its limit.
- No test has made the rubber band act: in the boots of the zones as they are, the ODD fan's target never rose more than 500 rpm above the CPU fan's.
- The fan loop knows one machine, the 17-inch iMac G5. On the 20-inch, whose profile pairs the GPU and the north bridge with other fans and aims the GPU at 80 °C, and on any other model, OpenSMU leaves the fans to the SMU; each needs its own zones, from its own thermal profile.
- Under load, Leopard's plug-in raised all three fans' targets. Worked out from each fan's minimum and the profile's slopes, the three targets give the same processor power: the power rule, not a temperature, held them up. OpenSMU has no such rule, as it would need the processor's current and voltage, and under the same load it left its ODD fan at the minimum.
- L1, the deeper link state, is not set: L0s already takes the north bridge below Leopard, and L1 is untested on this link.
- OpenRadeonPM does not compare the link's exit latencies with what the GPU accepts: the GPU accepts 128 ns for L0s, and the U4's port advertises 128 to 256 ns.
- The engine and memory clocks keep the firmware's 400 and 300 MHz. X.Org and Linux can lower them at idle, which would need a test of its own.
- The primary DAC, the converter behind the external video port, stays powered with nothing plugged in.
- OpenRadeonPM knows one GPU on one machine. The 20-inch iMac G5 and other Macs with an ATI GPU are untested and left alone.
- The image does not support sleep, so OpenRadeonPM has no sleep or wake handling; a GPU reset would undo its settings.
- The image has no driver for the GPU itself: no acceleration, no brightness control, and the screen stays on.

## Where to look

- [OpenSMU](../synthesis/opensmu.md), for the fan loop, the sensors' formats and the calibration; [replacements/OpenSMU/FanControl.cpp](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenSMU/FanControl.cpp) (the zones, the rubber band and the loop); [D81](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d81), OpenSMU's row, its fan part.
- [replacements/OpenRadeonPM/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenRadeonPM/), and [D117](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d117), its row.
- [hardware/powermac12-1.md](https://github.com/nyg/PowerDarwin/blob/master/hardware/powermac12-1.md): the platform plug-in's row, and the GPU's closed power settings, among the closed drivers.
- In AppleMacRISC4PE-186.3.1: [IOPlatformPlugins/PowerMac12_1PlatformPlugin/](https://github.com/apple-oss-distributions/AppleMacRISC4PE/tree/AppleMacRISC4PE-186.3.1/IOPlatformPlugins/PowerMac12_1PlatformPlugin), [ThermalProfiles/](https://github.com/apple-oss-distributions/AppleMacRISC4PE/tree/AppleMacRISC4PE-186.3.1/ThermalProfiles), and the profile's values in the `Info.plist` of `PowerMac12_1_ThermalProfile` inside `AppleMacRISC4PE.pbproj/project.pbxproj`. In AppleMacRISC4PE-204.0.9: `IOPlatformPlugins/PlatformPlugin-README`.
- Linux's [`drivers/macintosh/windfarm_pm121.c`](https://github.com/torvalds/linux/blob/master/drivers/macintosh/windfarm_pm121.c), the same control for Linux.
- In AppleHWSensor-190: `IOI2CLM7x.cpp` and `IOI2CMaxim6690.cpp`.
- X.Org's [xf86-video-ati 6.14.6](https://gitlab.freedesktop.org/xorg/driver/xf86-video-ati/-/tree/xf86-video-ati-6.14.6/src): `radeon_pm.c` (`LegacySetClockGating`), `radeon_reg.h`, and `radeon_chipinfo_gen.h`, which lists `0x5B62` in the RV380 family.
- Linux's [`drivers/video/fbdev/aty/radeon_pm.c`](https://github.com/torvalds/linux/blob/master/drivers/video/fbdev/aty/radeon_pm.c) and [`radeon_base.c`](https://github.com/torvalds/linux/blob/master/drivers/video/fbdev/aty/radeon_base.c), read for facts only: dynamic clocks by default on Mobility chips only.
- In IOPCIFamily-110: `IOPCIBridge.cpp`, where `IOPCIExpressASPMDefault` is read and `setDeviceASPMBits` only puts it back. In IOGraphics-42: `IONDRVSupport/IONDRVFramebuffer.cpp`, the last release that publishes `IOATINDRV`.
