# Elastomer user manual

Version 1.3.0

![Elastomer in light mode](images/light.png)

## Start here

### Install or update on Windows

1. Close your DAW.
2. Delete any older `Elastomer.vst3` from `C:\Program Files\Common Files\VST3`.
3. Copy the new `Elastomer.vst3` folder there. For CLAP hosts, copy `Elastomer.clap` to `C:\Program Files\Common Files\CLAP`.
4. Open your DAW. In Ableton Live, click **Rescan** in the plug-in settings if Elastomer doesn't appear.

`Elastomer.exe` runs without a DAW. On Linux, copy the plugins to `~/.vst3` and `~/.clap`. On a Mac, copy `Elastomer.vst3` to `~/Library/Audio/Plug-Ins/VST3`. The README explains how to get the Mac version and how to allow it to open.

### Make a first sound

1. Click the preset name at the top and pick **Latex Bass**.
2. Play low notes, or click the keys at the bottom.
3. Drag **Position** in Oscillator A. The wave you see is the wave you hear.
4. Click **Mutate** a few times. It nudges some settings at random and leaves volume, tuning and steps alone.

Presets under **Sequences** play steps. Hold one low key to hear them.

## The window

**Sound** and **Song** at the top switch between two screens. Sound is for designing sounds and writing steps. Song is for playing sequences, arranging them and finishing the mix.

Drag the bottom right corner to resize. Text and lines are redrawn at every size, so they stay sharp. When the window is too small to show everything at a readable size, the panels move to pages with tabs at the top.

| To do this | Do this |
|---|---|
| Change a control | Drag up or down, or scroll |
| Change it finely | Hold Shift while dragging |
| Reset it | Double-click a knob or bar |
| Remove a step lock | Right-click the control. Without a lock, this resets it |
| See what it does | Rest the mouse on it |
| See its exact value | Rest the mouse on it, or start dragging |
| Close a menu or Settings | Press Esc or click outside it |
| Undo or redo | Ctrl+Z or Ctrl+Shift+Z (Cmd on a Mac), or the arrow buttons beside the sequences |

A small dot moving around a knob shows where an envelope, LFO or the pad is pushing it.

### Settings

The sun or moon button switches between light and dark. The gear opens the rest:

- **Color scheme:** six sets of colors, each with a light and a dark version.
- **Your colors:** pick a part of the synth, then drag in the color field. Light and dark keep separate colors. **Reset all colors** brings back the Candy scheme.
- **Text:** from 80 to 160 percent. Larger text means fewer panels per page.
- **Window:** three ready-made sizes.
- **Explain controls on hover:** turns these tooltips off or on.
- **On-screen keyboard:** hides the piano keys to give the panels more room.
- **Fewer screen updates:** redraws the moving graphs less often. The sound doesn't change.

![The settings](images/settings.png)

These choices apply to every Elastomer on your computer. They are not part of a sound or project.

## How a sound is made

Oscillators A and B and noise go through the filter, then drive, volume and downsampling. After that come the shared effects: body, EQ, flanger, squash, delay, reverb and clip. The sub joins after the filter, so the low end stays solid while the filter moves.

### Oscillator A and B

Each oscillator plays one of 20 tables of 32 related waves, or one of two tables of your own.

| Control | What it does |
|---|---|
| Position | Moves through the waves in the table. Sweeping it is the main way to make a sound morph |
| Warp and Amount | Bends the wave: Sync, Formant, Bend, Squeeze, Mirror, Steps, Fold, FM or Ring. FM and Ring use the other oscillator, even when you can't hear it |
| Bits | Adds gritty, stepped digital noise |
| Semitones, Fine | Tune oscillator B against A |

The buttons above the wave change what the picture does:

- **View:** see the table. Drag sideways to move Position.
- **Draw:** draw one wave with the mouse.
- **Harmonics:** draw 32 bars. The left bar is the note itself and the others add brightness.
- **Import:** open a WAV file. Files of up to 2048 samples become one wave. Longer files are cut into waves of 2048 samples.

If you draw on a built-in table, Elastomer first copies it to **User 1** (or **User 2** for oscillator B). The strip below the picture selects which wave you edit. To design a morph, draw the first and last wave, then click **Morph** to fill in the ones between.

### Mix

**Mix** fades from A to B. **Sub** adds a sine one or two octaves down, and **Noise** adds noise that **Color** makes darker or brighter. **Unison** stacks up to seven copies, spread by **Detune** and **Width**.

**Phase** set to Reset starts every note the same way, which gives consistent hits. **Core** set to Digi reads the wave coarsely, for an early digital sound.

The **wave envelope** pushes Position at the start of each note. **To A** and **To B** set how far, in either direction.

### Pitch

- **Sweep** starts the note away from its pitch and slides back over **Time**. **Curve** sets whether that is even or fast at first.
- **Spring** bounces the pitch like a stretched rubber band. **Tension** is the speed of the bounce and **Damping** is how soon it settles.
- **Snap** at the top turns slides into steps or a scale.
- **Glide** slides between notes, either only when they overlap (Legato) or always.
- **Mono, Legato, Poly:** Poly plays up to eight notes.

### Volume

**Attack, Hold, Decay, Sustain** and **Release** shape each note. **Snap** goes from a straight fade to a sharp pluck. **Velocity** sets how much quieter soft playing is, and **Velocity to** can also send it to any other control. **Bend** is the range of the pitch wheel.

### Filter

**Base** removes everything below it. **Width** is the distance from Base up to where the highs are cut, so moving Base moves the whole band. The two **peak** knobs add resonance at each end. The filter envelope moves Base and Width by the amounts in **Base env** and **Width env**.

### Effects

| Effect | What it does |
|---|---|
| Drive | Left of center is cleaner, right of center overdrives. Four types: Soft, Hard, Fold and Rect |
| Downsample | Crunchy, ringing low sample rates |
| Body | Rings the sound through rubber, plastic, glass, metal or skin, tuned to your note |
| EQ | One bell-shaped boost or cut |
| Flanger | Sweeping, hollow or metallic movement |
| Delay | Send left of center for a stereo echo, right for ping-pong. Feedback above 64 builds up into saturation |
| Reverb | Small sizes turn into a metallic ring |
| Squash | A three-band compressor that lifts quiet detail and holds down peaks |
| Clip | Pushes the final sound into a clipper for loudness and edge |

### LFOs

Each of the three LFOs moves the control you choose at the top. **Speed** follows the tempo, and the multiplier beside the shape makes it up to 256 times faster. **Interlace** chops the movement on and off.

The trigger setting decides when it starts. Free never restarts, Trig restarts on every note, and Hold freezes one value per note. One and Half stop after a full or half cycle, which makes the LFO an extra envelope. LFO 1 can also move the settings of LFOs 2 and 3.

### Pad

Drag the pad to move two controls at once. It springs back when you let go. The mod wheel also moves Y.

## Sequences

Elastomer holds 16 sequences, shown as a row of slots. One plays at a time, and it is always the one you see and edit.

![The sequence row and the steps](images/sequences.png)

Each sequence remembers everything: its steps, a complete sound with every knob, and its own drawn waves. Turning a knob changes only the sequence that is playing. Pad positions, tempo, sequencer mode, **Latch**, **Root**, **Launch** and the master chain are shared by all of them.

### Play and switch

| To do this | Do this |
|---|---|
| Start a new sequence | Click an empty slot. It begins with the current sound and no steps |
| Play another sequence | Click its slot. An outline means that it is waiting for its turn |
| Choose when it takes over | Set **Launch**: at once, next step, next beat, next bar or sequence end |
| Keep it running without a key | Turn on **Latch**, then press a key once. Turn Latch off to stop |
| Rename, copy, color, save or clear it | Right-click its slot, or click the three dots |
| Delete it | Play another sequence, then right-click its slot |

A sequence without steps lets you play its sound with the keys.

### Write steps

One voice can be a different instrument on every step. Load **One Voice Kit** and hold a low key to hear a kick, a bubble and a squeak from a single sequence.

1. Click the large step buttons to place notes. This turns the sequencer on in **Key** mode.
2. Hold a key. The steps play and follow the key you hold.
3. Drag the small graph above a step to change its note.
4. For more than 16 steps, open page 2, 3 or 4 and add a step there. **Double the length** in the slot's menu repeats what you have.

Right-click a step to slide into it, and scroll on it to add rolls.

### Give a step its own sound

1. Click the small button below a step. The panel gets a yellow outline.
2. Turn any knob. The value applies to that step only, and the knob shows it in yellow. This is called a lock.
3. Click **Done**, or press Esc.

**Sound...** goes further: it gives the step a whole preset, or locks everything as it is now. It also copies and pastes steps. A lock lasts until the next step that has a note or a lock. A step can have locks without a note, and then reshapes the sound that is already playing.

### Record

1. Click the round **Record** button.
2. Play. The first key starts the sequence, and in an empty sequence it also becomes the root. Notes land on the nearest step with their velocity and length.
3. Turn knobs while it runs. Every step that passes takes the value as a lock.
4. Click **Record** again to stop. One Undo takes back the whole recording.

Knob moves are recorded from Elastomer's own window, not from Ableton's controls or a hardware controller.

### Follow the song

**Host** mode plays in time with your DAW's timeline instead of starting with your key. With **Latch** on, the sequence starts and stops with the song, and plays from the note in **Root** until you press a key.

If you jump to another place in the song, the steps fall back in line with the bars, so the same place always sounds the same.

### Presets and your sequences

If the current sequence has steps, Elastomer asks where a preset should go:

- **Add it as a new sequence** puts it in the next empty slot. If all 16 are used, you choose one to replace.
- **Use its sound for my steps** keeps your steps and their timing, and changes only the sound.

After that you can go on browsing with the arrows. The presets take the same place without asking again, until you change something.

### Automation

Automation from your DAW always goes to the sequence that is playing and changes its sound. A sequence that takes over starts with its own settings, until the automation moves again.

## Song

![The Song screen](images/song.png)

The pads are the same 16 sequences as on the Sound screen, with a view of their steps. Click one to play it.

### Arrange

1. Click **+** in the arranger and pick a sequence. Add more the same way.
2. Click a block to set its **Repeats** and **Transpose** below. Drag a block to move it.
3. Click **Play arrangement**. In **Key** mode, hold a key. In **Host** mode it plays along with your song.

When a block ends, the next one begins. With **Loop** on, the arrangement starts again after the last block. With Loop off, it stops there.

- Blocks last as long as the sequence, times its repeats. If you change the length or rate of a sequence, its blocks change too.
- In Host mode the arrangement starts at beat 1 of your song, and jumping to another place in the song lands on the right block and step.
- A sequence without steps is a pause of the same length. If you delete a sequence that is still in the arrangement, its block becomes a bar of silence.
- If you click a pad while the arrangement plays, you take over by hand. Click **Play arrangement** to hand control back.

### Control it from your DAW

- **Sequence** is a control you can automate. Set it to a number from 1 to 16 and that sequence takes over when **Launch** says so. In Ableton Live, click **Configure** on the device, then click a pad: Sequence appears in the list. You can then automate it in clips or in the arrangement.
- **Launch keys** turns the 16 lowest keys, C-2 to D#-1, into buttons for sequences 1 to 16. They make no sound of their own.
- **Play Arrangement** can be automated as well. While the arrangement plays, it has priority over the other two.

### Master chain

These three work on everything Elastomer plays, and they are the same for all sequences. All are off at first.

| Part | What it does |
|---|---|
| Master EQ | Raises or lowers lows, mids and highs by up to 12 dB. Drag the round handles, or use the knobs. Double-click a handle to make it flat |
| Master compressor | Evens out the level above **Threshold**. A slow **Attack** keeps hits punchy, a short **Release** pumps. **Mix** blends the untouched sound back in |
| Master limiter | Keeps peaks below **Ceiling**. Raise **Gain** to make everything louder. It adds no delay |

They affect Elastomer only, not the rest of your song.

## Recipes

Start from the **Init** preset each time.

| Sound | Settings |
|---|---|
| Bubble | Sweep about -20 semitones, Curve near 0, short Decay, Sustain 0. The pitch rises as the sound dies away, like a real bubble |
| Rubber bass | Table Latex, To A +40, Spring +4 semitones with Tension near 12 Hz, Sub 50 %, Width 58, Width peak 60, Squash 30 % |
| Hard kick | Sweep +46 semitones, high Curve, Drive up, Clip a quarter up |
| Metal hit | Table Sheet metal, some Noise, Body on Metal at 60 %, Reverb with Size below 15 |
| Balloon squeak | Table Squeak, Warp on Formant, Base near 600 Hz with a high Base peak, a small Random LFO on Pitch, long Glide |
| Doll voice | Table Babble, a Tri LFO on A Position, Glide on Always |

## Saving

Your DAW saves everything with the project: all sequences with their sounds, steps and drawn waves, the arrangement and the master chain. To use one elsewhere, click **Save** to write it to an `.elasto` file. **Save all sequences** in the slot's menu writes the whole set and its arrangement to an `.elastoset` file. **Open** reads both.

Projects and files from versions 1.0 and 1.1 open as a single sequence.

## If something isn't right

| Problem | Try this |
|---|---|
| The window looks blurred on Windows | In Ableton Live, right-click the device's title bar and turn off **Auto-Scale Plug-In Window**. Then close and reopen the window |
| Text is too small | Open Settings and click **Larger**, or drag the window bigger |
| Some panels are missing | Look for the page tabs at the top, or enlarge the window |
| Oscillator B is silent | Turn **Mix** to the right |
| A knob changes only one step | A step is selected. Click **Done** |
| Steps play when you expect a note | Set the sequencer to **Off**, or switch to a sequence without steps |
| Another sequence doesn't start right away | It waits for the moment set by **Launch** |
| A sequence doesn't stop | Turn off **Latch**. In Host mode, stop the song or turn off **Play arrangement** |
| Sequences change by themselves | Turn off **Play arrangement**, and look for automation of **Sequence** in your DAW |
| The lowest keys make no sound | Turn off **Launch keys** |
| Typing a name does nothing | Some DAWs keep the keyboard to themselves. Click one of the suggested names |
| Presets don't appear in the DAW's browser | They are in the menu at the top of Elastomer's own window |
| The CPU load is high | Lower Unison, or use Mono instead of Poly. Turn on **Fewer screen updates**, or close the window |

Elastomer is an independent project. It is not affiliated with or endorsed by Elektron or SOPHIE's estate.
