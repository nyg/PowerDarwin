# Sound

## What you will learn

- How sound travels on an iMac G5 (`PowerMac12,1`) from memory to the speakers, and which driver handles each part.
- Which parts Apple never published, or published empty, and what stands in for them: OpenOnyx for the codec's plug-in, `openplay` for CoreAudio.
- What the codec needs from OpenOnyx: its reset line, its mutes, and its input's selection and gain.
- How playing and recording were proved on the iMac.

## What works

On the iMac, the image plays sound through the internal speakers and the headphone socket, and records from the internal microphone, with `openplay`. When headphones go in, AppleOnboardAudio moves the output from the speakers to them, and back when they come out, as on Leopard. The line input is untested, AppleOnboardAudio's DSP is missing, and no program but `openplay` plays or records sound, since CoreAudio is closed.

QEMU's `mac99` imitates no audio codec ([PowerPC Macs and QEMU's mac99](../background/powerpc-macs.md#what-it-can-and-cannot-test)), so sound is proved on the iMac alone.

## From memory to the speakers

The iMac's sound runs from memory to the speakers through four parts. A DMA engine reads samples from memory; I²S, a serial bus for audio, carries them to the codec, a PCM3052 chip whose DAC turns them into a voltage; the codec's settings, such as volume and mute, are written over I²C ([Hardware and boot basics](../background/hardware-basics.md#buses)). Darwin's drivers follow the same split: IOAudioFamily, the family; AppleOnboardAudio, the driver of Apple's built-in sound, with AppleDBDMAAudio as its engine and one plug-in per codec; and AppleI2S. On Leopard, programs reach the engine through CoreAudio, which is closed.

```mermaid
flowchart TB
    P[openplay] --> E[IOAudioFamily engine]
    E --> D[AppleDBDMAAudio: DMA]
    D --> I[I2S] --> C[PCM3052 codec]
    O[OpenOnyx] -->|"I2C: registers"| C
    O -->|"GPIO: reset line"| C
    C --> S[speakers, headphones]
```

### What Apple left out

- IOAudioFamily makes one call into the closed `OSvKernDSPLib`, `vDSP_vadd`, to add two buffers of samples.
- AppleOnboardAudio's DSP sources, the code that processes the samples on the processor before the DMA engine reads them, are empty.
- `AppleOnyxAudio`, AppleOnboardAudio's plug-in for the iMac's codec, is published as a 15-line stub.
- CoreAudio is closed, so nothing on the image plays or records sound without a program of the project's own.

## The codec: OpenOnyx

OpenOnyx ([D94](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d94)) is the project's plug-in for the PCM3052. It writes the codec's registers over I²C, and once the codec is set up it logs:

```text
OpenOnyx: PCM3052 codec set up
```

### Reaching the codec

The codec's I²C driver is IOI2CFamily's `IOI2CDevice`. Its personality, the `Info.plist` entry that tells IOKit which device a driver takes, is in `AppleIOI2CAudioCodec.kext`, a kext with no code by design. Without that kext, `IOI2CDevice` never starts and AppleOnboardAudio waits 10 seconds for it: a boot test on the iMac without it stopped at `Sound assertion "1" failed in "AppleOnboardAudio/PlatformInterfaceI2C_PlatformFunction.cpp" at line 193`. So `make-test-image` keeps that kext, while it removes the stub plug-ins ([Making the image](../method/making-the-image.md#the-drivers)).

### The reset line and the mutes

AppleOnboardAudio holds the codec's reset line at start-up and leaves its release to the plug-in, so OpenOnyx releases it.

AppleOnboardAudio also mutes the digital output whenever no S/PDIF cable is in. OpenOnyx keeps that mute to the digital stream. Applied to the DAC as well, the mute silences the codec's analog side: register 68 reads `0x03`, the DAC muted, where it reads `0x00` with the mute kept to the digital stream.

### The input and its gain

TI's data sheet for the PCM3052A gives the codec's register 72 two fields: bit 5, AML, picks the analog input, 0 for the line input and 1 for the microphone; bits 0 to 4, `PG[4:0]`, hold the input's gain as the gain in dB plus 8, from 4 (−4 dB) to 28 (+20 dB), every other code being a digital mute.

OpenOnyx sets AML when AppleOnboardAudio selects the internal microphone, `'imic'`, and clears it for `'line'`. Without AML, the codec listens to the empty line input: register 72 reads `0x07` with `'imic'` selected, and the microphone's levels do not move. OpenOnyx gives AppleOnboardAudio the gain's range as 4 to 28, the codes the data sheet gives, not four bits from 0 to 15, of which 0 to 3 are a mute.

## Playing and recording: `openplay`

Nothing on the image plays sound without CoreAudio, so the project wrote `openplay` ([D95](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d95)), which does what CoreAudio's lowest layer does: it registers a buffer with the engine through IOAudioFamily's published interface and writes a tone or a WAV file into it a little ahead of the hardware.

Nothing could record without CoreAudio either, so `openplay` has a record mode: `openplay -r file.wav` registers a buffer with the engine's input stream, starts the engine, and copies what the hardware wrote into it, a chunk at a time, through IOAudioFamily's `performClientInput`, to a 16-bit WAV file, printing the peak level every half second. `-g` sets the input's gain.

## How it is built

- IOAudioFamily 169.4.5, with [D87](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d87). It exports the same 739 functions as Leopard's.
- AppleOnboardAudio 258.3.1, with its engine AppleDBDMAAudio, and four deviations: [D88](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d88), [D89](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d89), [D90](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d90) and [D93](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d93).
- OpenOnyx, in [replacements/OpenOnyx/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenOnyx/) ([D94](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d94)).
- `openplay`, in [replacements/OpenPlay/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenPlay/) ([D95](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d95)).

`make-test-image` puts AppleOnboardAudio on the image without its stub codec plug-ins, and keeps `AppleIOI2CAudioCodec.kext` ([Making the image](../method/making-the-image.md#the-drivers)).

## What differs from Apple's

### OpenOnyx in place of `AppleOnyxAudio` (D94)

`AppleOnyxAudio`, the plug-in for the iMac's codec, is published as a 15-line stub, so without a stand-in AppleOnboardAudio has no codec. For a closed part, rule 2 leaves the feature out or writes an open replacement ([The rules](../method/rules.md#rule-2-the-smallest-fix-in-this-order)), and the project wrote its own, OpenOnyx ([D94](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d94)), under the MIT licence, with the list of registers and their first values copied from FreeBSD's `onyx.c` under its BSD licence. It releases the codec's reset line, keeps AppleOnboardAudio's S/PDIF mute to the digital stream, and sets the input and its gain as the data sheet gives them ([The codec: OpenOnyx](#the-codec-openonyx)).

### `openplay` in place of CoreAudio (D95)

CoreAudio is closed, and nothing else on the image plays or records sound. [D95](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d95) adds `openplay`, which does what CoreAudio's lowest layer does through IOAudioFamily's published interface ([Playing and recording](#playing-and-recording-openplay)).

### The smaller ones

- [D87](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d87): IOAudioFamily's one call into the closed `OSvKernDSPLib`, `vDSP_vadd`, which adds two buffers of samples, is replaced with a loop. IOAudioFamily exports the same 739 functions as Leopard's.
- [D90](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d90): AppleOnboardAudio uses a codec name and a count that no source defines: `PlatformInterfaceI2C.h:48: error: 'kCodec_NumberOfTypes' was not declared in this scope`. D90 adds them.
- [D93](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d93): AppleOnboardAudio calls a function that no source defines, which D93 writes ([Kinds of deviation](../synthesis/kinds-of-deviation.md#worked-example-a-function-no-published-source-defines-d93)).
- [D88](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d88): AppleOnboardAudio needs its dependencies in the build list to build ([The build list's gaps](../synthesis/kinds-of-deviation.md#the-build-lists-gaps)).
- [D89](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d89): AppleOnboardAudio needs CoreAudio's SDK headers to build, which go into the build environment.

## How it is proved

Every test ran on the iMac.

A boot test with `AppleIOI2CAudioCodec.kext` kept let OpenOnyx log `OpenOnyx: PCM3052 codec set up`, and the registry matched Leopard's: the output selector at `'ispk'`, the internal speakers, moving to `'line'` when headphones went in and back within 5 seconds when they came out.

Another boot test compared AppleOnboardAudio's state with Leopard's while `openplay` played, with an OpenOnyx that applied the S/PDIF mute to the DAC. I²S, the reset line, the amplifier mutes and the DMA (16 loops of the buffer in 6 seconds on both) were the same; but the codec's register 68 read `0x03`, the DAC muted. With the mute kept to the digital stream, register 68 read `0x00`, and the tone and a speech file were heard on the speakers and the headphone socket.

Another boot test checked the microphone. Register 72 read `0x27` with `'imic'` selected: AML set, and the gain at OpenOnyx's default, code 7, −1 dB. `openplay -r` recorded 15 seconds of silence and then speech: 661,500 frames, none late, at an RMS level of −57 to −67 dBFS for the first 5 seconds and −38 to −42 dBFS from 5.5 seconds on. `openplay` played it back through the speakers, and the speech was heard. With the gain at its maximum (`-g 100`), register 72 read `0x3c`, code 28: the silence rose to −48 dBFS and the speech peaked at −2.0 dBFS, with no sample clipped. The microphone is mono, its two channels equal in every frame.

## What is missing

- The line input, which no test has used.
- AppleOnboardAudio's DSP, whose sources are empty.
- Sound for any program but `openplay`: CoreAudio is closed ([What stays closed](../synthesis/what-stays-closed.md)).

## Where to look

- DEVIATIONS.md: [D87](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d87) to [D90](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d90), and [D93](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d93) to [D95](https://github.com/nyg/PowerDarwin/blob/master/DEVIATIONS.md#d95).
- Patches: [IOAudioFamily-169.4.5](https://github.com/nyg/PowerDarwin/blob/master/patches/IOAudioFamily-169.4.5/), [AppleOnboardAudio-258.3.1](https://github.com/nyg/PowerDarwin/blob/master/patches/AppleOnboardAudio-258.3.1/).
- Replacements: [replacements/OpenOnyx/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenOnyx/), [replacements/OpenPlay/](https://github.com/nyg/PowerDarwin/blob/master/replacements/OpenPlay/).
- [scripts/make-test-image](https://github.com/nyg/PowerDarwin/blob/master/scripts/make-test-image): the kexts kept and removed.
- [hardware/powermac12-1.md](https://github.com/nyg/PowerDarwin/blob/master/hardware/powermac12-1.md): `OSvKernDSPLib` and `AppleOnyxAudio` among the closed drivers.
- TI's data sheet for the PCM3052A, for register 72; FreeBSD's `onyx.c`, for the registers' first values.
