# Anginotron

A quarter-tone band in one instrument for the MPC: lead guitar, bass and drums on the pads. By yourmind music.

![Anginotron's first page: the three triangle musicians play what you play](docs/screenshots/play.png)

## Watch the tutorial

[![Watch the Anginotron tutorial on YouTube](https://img.youtube.com/vi/DAPE9FkQ2UI/maxresdefault.jpg)](https://youtu.be/DAPE9FkQ2UI)

[Anginotron tutorial on YouTube](https://youtu.be/DAPE9FkQ2UI)

## What it does

- **Quarter tones on the pads**: 24 notes to the octave, or only the notes of a scale, or ordinary semitones
- **Lead guitar, bass and a drum kit**, all synthesised, without samples
- **Two step sequencers of your own**, for drums and bass, that follow the meter
- **13 meters** from 4/4 to 17/4, with 7/8, 10/4 and 15/8 on the way
- **GENERATE**: 99 looping riffs in odd meters that the band plays by itself, if you want it to
- **Three triangle musicians** who play what you hear
- **Anginotron OUT**, a small effect that puts the guitar, bass, drums or triangle on a track of its own

Anginotron is for standalone MPCs with MPC OS 3.10.1 or later. It has been used on an MPC XL with MPC OS 3.11. Other models have not been tried yet.

**Contents:** [Install](#install) · [First steps](#first-steps) · [Separate outputs](#separate-outputs) · [Recording with a count-in](#recording-with-a-count-in) · [The pages](#the-pages) · [If something does not work](#if-something-does-not-work) · [Manual](docs/MANUAL.md)

## Install

1. On the MPC, open **Preferences > Enhancements (Beta)**. Switch on **Enable Enhancements** and **External Plugin Support**.
2. Download `Anginotron-and-OUT-1.3.3.zip` from the [releases](../../releases) and unpack it. It works on every supported MPC.
3. Copy both folders, `yourmind music - VST - Anginotron` and `yourmind music - VST - Anginotron OUT`, into a folder named `VST2 Plugins` at the top of your MPC's drive, a USB drive or an SD card. Make `VST2 Plugins` if it is not there. Copy the whole folders, not only what is inside them.
4. Restart the MPC.

You should now have `<your drive>/VST2 Plugins/yourmind music - VST - Anginotron/`, with folders named `VST` and `Plugin Skins` inside. Anginotron is in the browser under **External Plugins**, Anginotron OUT among the insert effects.

**To update:** replace both folders with the new ones and restart the MPC. Your projects keep working.

External plugins run inside the MPC's software. Save your project before you try a new one.

## First steps

1. Load **Anginotron** on a plugin track. The first preset, *Empty (Record)*, plays nothing by itself: it is a blank page for your own playing.
2. Play the pads. With **Pads** on *Split*, C1 to D#2 are drums, E2 to D#4 bass, E4 and up lead guitar. Choose *Lead*, *Bass* or *Drums* to give one of them all the pads.
3. **Layout** *Quarter* makes every pad a quarter tone. *Scale* leaves out the notes that are not in the chosen scale.
4. Open **DRUM SEQ** or **BASS SEQ**, tap a few cells and press Play on the MPC. The steps go on while you record the lead guitar.
5. Open **GENERATE** and press the big button, then Play: the band invents a riff. **FROM RIFF** on a step sequencer page takes its drums or bass over for you to change.

There are six keys below the MPC's screen and eight pages: press GENERATE again for OWN RIFF, and GUITAR again for RHYTHM.

## Separate outputs

The MPC plays only the first stereo output of a plugin. To give a part its own track, with its own effects and fader:

1. Insert the effect **Anginotron OUT** on another track, best an empty audio track.
2. Choose Lead, Guitars, Bass, Drums or Triangle. **MOVE** takes the part out of Anginotron's mix, **COPY** leaves it there too.
3. Insert the MPC's own effects after it.

![Anginotron OUT](docs/screenshots/out.png)

Use one OUT for each part, and one Anginotron in the project.

## Recording with a count-in

The MPC tells plugins that it is playing while it is still counting in. Anginotron waits and starts with bar 1. It cannot see how your MPC is set, so set **MPC COUNT-IN** on the GENERATE page to the same: **1 BAR** (as it comes), **2 BARS**, or **OFF** if you record without a count-in. Choose **REC + PLAY** if your MPC also counts in when you only press Play.

## The pages

![The musicians in motion](docs/screenshots/play.gif)

- **PLAY**: pads, tuning, root and scale, the four levels, and the three musicians.
- **GENERATE**: the band's own riffs, the meter and the count-in. **OWN RIFF** holds 16 steps for a riff of yours.
- **DRUM SEQ** and **BASS SEQ**: grids for up to 8 bars, with recording from the pads, copy and paste of bars, and undo.
- **GUITAR**: drive, tone, strings, pedals and phrasing. **RHYTHM**: the sound of the bass and the drums, and the volume.
- **TRIANGLE**: the triangle, the wail, and how much its player fools around.

| GENERATE | DRUM SEQ |
| --- | --- |
| ![The GENERATE page](docs/screenshots/generate.png) | ![The DRUM SEQ page](docs/screenshots/drum-seq.png) |

| BASS SEQ | GUITAR |
| --- | --- |
| ![The BASS SEQ page](docs/screenshots/bass-seq.png) | ![The GUITAR page](docs/screenshots/guitar.png) |

Every control is explained in the [manual](docs/MANUAL.md).

## If something does not work

| Problem | Check |
| --- | --- |
| Anginotron is not in the browser | The folders' place and both switches from [Install](#install), then restart the MPC |
| Nothing plays when I press Play | That is how the first preset is meant: switch on GENERATE, or put steps into DRUM SEQ or BASS SEQ |
| The band starts during the count-in | Set MPC COUNT-IN on the GENERATE page like your MPC |
| The band comes in one bar late when recording | Your MPC records without a count-in: set MPC COUNT-IN to OFF |
| The pattern jumps when the sequence loops | Set the length of the MPC sequence to whole bars of the same meter |
| The GENERATE page is dark | GENERATE is off. Only the meter and the count-in can be changed then |
| Anginotron OUT says NO ANGINOTRON | Load Anginotron on another track of the same project |
| The MPC does not start properly | Take the folders off the drive and restart |

If it still does not work, open an [issue](../../issues) with your MPC model and MPC OS version.

## Building

`Anginotron/` and `AnginotronOut/` are plugin projects for Akai's [MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) 1.2. With the SDK on your computer, run

    bash build.sh <folder of the SDK>

It copies both projects into the SDK, draws the pictures, builds both plugins and packs the zips into `dist/`. `bash tests/run.sh <folder of the SDK>` then runs the tests against a simulated MPC. You need Python 3.9 or later with Pillow, a C++17 compiler and `zip`.

The zips ending in `armv7` and `aarch64` are made from the `-mpc-sdk.zip` files with `tools/sdk_release.py` from [Open MPC](https://github.com/open-mpc/mpc-vst-plugins).

The plugins use no network and start no other programs.

## Licence

Anginotron and Anginotron OUT are released under the [MIT licence](LICENSE).

The style is inspired by microtonal math rock. All sounds, riffs and pictures were made for this plugin: it contains no samples, no recordings, no transcriptions and no artwork of any band.

The way Anginotron OUT gets a part onto another track follows [Percolator](https://github.com/saustin2010/mpc-vst-percolator) by saustin2010 (MIT, see [NOTICE.txt](NOTICE.txt)). What the MPC reports during a count-in was first written down in the [mpc-vst-plugins notes](https://github.com/saustin2010/mpc-vst-plugins).

Anginotron is not made, tested or supported by Akai or inMusic.
