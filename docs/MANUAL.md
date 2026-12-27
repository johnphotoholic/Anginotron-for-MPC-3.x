# Anginotron: manual

Install: see `INSTALL.txt`. The plugin is an instrument; **Anginotron OUT** is an effect that belongs to it.
The first preset, *Empty (Record)*, has no riff and no drum pattern: record your own pads into the MPC sequence.

## Playing

**Pads** chooses what the pads play. In *Split*, notes C1 to D#2 are drums, E2 to D#4 bass, E4 and up lead guitar.
*Lead*, *Bass* and *Drums* give one part all the pads.

**Layout** chooses the tuning of the pads:

| Layout | Each pad is |
|---|---|
| Quarter | the next quarter tone: 24 pads to the octave |
| Scale | the next note of the chosen Scale, so nothing is out of the scale |
| Piano | an ordinary semitone |
| Snap | a semitone pulled to the nearest note of the Scale |

A `+` in a note name means a quarter tone higher (E+ lies between E and F). Mod wheel and pad pressure add vibrato.
**Slide** above 0 makes the lead one-voiced and slides between overlapping notes, as on a fretless neck.

**Release** on the GUITAR page and **Bass Release** on the RHYTHM page set about how long a note is heard after you let the key go: 0.04 s stops
it at once, 5 s lets it fade like an open string. Both start at half a second. While you hold the key the note simply rings. A new bass note ends
the one still ringing. Both are for the notes you play; riffs and steps keep their own lengths.
Everything on the GUITAR page is for the guitars only. With *Pads* on *Split* they start at E4; choose *Lead* to have them on all pads.

Drum pads from the first: kick, snare, closed hat, open hat; ghost snare, rim, tambourine, cowbell; low, mid, high tom,
ride; crash, dry cymbal stack, triangle, wail.

## DRUM SEQ and BASS SEQ: your own steps

Two pages with a grid you tap. They run from the plugin while you record lead guitar, triangle or anything else into the MPC track.
Both start blank, and nothing sounds until you put something in. Your steps are saved with the project.

1. Choose the **Meter** on the GENERATE page (or with its Q-Link on these pages). One column is a sixteenth: 7/8 has 14 columns per bar,
   5/4 has 20. Bright columns are the start of a group, the yellow one is the start of a bar. (10/8 is as long as 5/4.)
2. Choose the length. **BARS** 1, 2, 4 or 8 follows the meter. **STEPS** 16, 32 or 64 ignores it, so the pattern shifts against the bar.
   Very long meters stop at 160 steps: 10/4 at 2 bars, 17/4 at 2 bars.
3. Tap cells. The first tap switches **PLAY STEPS** on. **PAGE** shows the next part of a long pattern.
4. Press Play on the MPC. The steps follow its song position, also while GENERATE is off.

- Drums: **KIT** and **TOMS +** show the two halves of the kit. SOFT, NORMAL and ACCENT set how hard the next taps hit.
- Bass: the rows are the notes of the chosen Root and Scale. **HIGHER** and **LOWER** move them. **LENGTH** is the length of the next note in steps.
  One note at a time. A hollow triangle is a note that lies between two rows, for example after you changed the scale.
- **REC** writes what you play on the pads into the nearest step while the MPC plays.
- **COPY BAR** remembers the bar you see, **PASTE BAR** puts it into the bar you see: copy, choose another page, paste, as often as you like.
  PASTE BAR turns yellow once a bar has been copied. In long meters a bar has two pages; both are copied. Drums and bass have their own copy.
- **FROM RIFF** takes over what the riff generator plays, to edit it. **CLEAR**, and **UNDO** for the
  last change.
- PLAY STEPS replaces the generated drums or bass only. The generated guitars still follow GENERATE.
- Set the length of the MPC sequence to whole bars of the same meter, or the pattern jumps back when the sequence loops.

There are six keys below the MPC's screen and eight pages: press GENERATE again for OWN RIFF, and GUITAR again for RHYTHM.

## TRIANGLE: the triangle player

Level, tuning, ring, brightness, pan and echo of the triangle; level, tuning, length and vibrato of the wail. **Tri Plays** chooses his part when a
riff or drum steps run (with the riff, every bar, on accents, off-beats, eighths, or not at all). **Gags** chooses how often he fools around.

## Separate outputs: Anginotron OUT

Normally everything comes out of Anginotron's own mixer. The MPC plays only the first stereo output of a plugin
(github.com/inmusic-software/mpc-plugin-builder-sdk, issue 48), so a part gets its own track through a small effect:

1. Make an audio track (or use any other track) and insert the effect **Anginotron OUT**.
2. Choose Lead, Guitars, Bass, Drums or Triangle. **MOVE** takes it out of Anginotron's mix, **COPY** leaves it there too.
3. Insert the MPC's effects after it, and use that track's fader, sends and output.

The lamp shows whether it has found Anginotron. While an OUT is in use the whole band sounds one audio block (about 3 ms) later, so everything stays together.
Use one OUT per part, and one Anginotron per project with it: the first one feeds the outs. Remove the effect and the part returns to the mix.
The echo and room of Anginotron itself stay in the main mix; turn Room and Delay down there if you want the part completely dry.

## GENERATE: riffs the plugin plays by itself

- **GENERATE** is the main switch for everything the plugin invents. It is off at first; press it, or turn its Q-Link, and it lights up. While it is off
  the rest of the page is dark and locked, except **Meter**, which the step sequencers use too.
- **Start** says when the band plays: *MPC Play* follows the MPC's play button and song position; *Hold Pad* runs the band while a bass or lead pad is held, on that
  note; *Free* always runs.
- **Meter**: 13 meters from 4/4 (3+3+2) to 17/4. The picture shows the groups; the yellow triangle is the accent.
- **MPC COUNT-IN**: set it like the count-in of your MPC, so that the band starts with bar 1 and not during the count-in. See below.
- **Drum Feel**: *Follow* accents the groups, *Square 4/4* plays a straight beat across the odd riff.
- **Riff**: 1 to 99 are written by the plugin and always come back the same. 0 is **Own**: set the notes on the OWN RIFF page.
- **Loop Build** adds and drops loops by itself, like a looper performance. The LOOPS switches do it by hand.
- **Root Move** shifts the root each cycle, for example up a quarter tone.
- The PHRASING controls on the GUITAR page: **Riff Bends** makes riff notes bend up from a quarter tone below, **Staccato** shortens them,
  **Sub Octave** adds an octave divider to the lead, **Ring Sweep** moves the ring modulator.

One cycle is four bars (two bars in 10/4 and 17/4). Set the length of the MPC sequence to a whole number of cycles, or set Start to Free,
or the MPC restarts the riff early when its sequence loops.

## The MPC's count-in

The MPC tells plugins that it is playing while it is still counting in. Anginotron waits for the real start, with GENERATE and with both step
sequencers. It cannot read the MPC's own setting, so set **MPC COUNT-IN** on the GENERATE page to match (it also has Q-Links there, and one on
each step sequencer page):

- **1 BAR** (at first) or **2 BARS**: the length of the MPC's count-in. **OFF**: the MPC does not count in.
- **RECORD**: the MPC counts in only when recording. **REC + PLAY**: also when you just press Play.

If the MPC records without a count-in while this is set to 1 BAR, the band comes in one bar late: choose OFF then. Pads always sound, also during the
count-in. A pad played just before bar 1 while REC of a step sequencer is on goes on step 1. Presets do not change this setting; projects keep it.
*Hold Pad* and *Free* do not follow the MPC and do not wait.

## The three musicians

They play what you hear: pads, notes recorded in the MPC track, and the built-in riffs.

- **Guitarist**: leans back with the upper neck for lead notes, stomps with the lower neck for bass notes, and shakes while you hold a note.
- **Triangle player**: jumps, spins and loses his hat on the *triangle* pad (15), screams on the *wail* pad (16), and now and then
  does his number by himself when the others have played for a while.
- **Drummer**: hits what sounds: snare, toms and cowbell, bass drum, hi-hat and ride, crash.

**Animation** on the TRIANGLE page switches them off. While nobody plays, nothing on the screen is redrawn. The pictures are sent from a
separate low-priority thread, never from the audio thread.

## Limits

- Plugins cannot send MIDI on the MPC, so the riffs cannot be recorded as notes into the MPC's own sequencer. What you play on the pads can.
- Use one Anginotron per project together with Anginotron OUT.
- Tuning error, measured on a computer: under 1 cent (a quarter tone is 50 cents).
