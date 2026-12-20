# BP Piano

BP Piano by Blind Producers is an 88-key stereo piano with 96 voices. It synthesizes the strings, hammer attacks, key returns and pedals in real time. It contains no recorded audio.

## Install

[Download the latest release](https://github.com/BlindProducers/bp-piano/releases/latest). Choose the components you want in the installer.

| Platform | Installer | Components |
| --- | --- | --- |
| macOS 13 or later, Apple silicon | PKG | VST3, Audio Unit, factory presets |
| Windows 10 or later, x64 | EXE | VST3, factory presets |

Both installers are unsigned. The Mac plug-ins are locally signed and have not been notarized.

On Mac, the installer puts the plug-ins in **Library → Audio → Plug-Ins → VST3** and **Components** in your home folder. On Windows, it installs the VST3 in `%LOCALAPPDATA%\Programs\Common\VST3`. Add that folder to your host’s scan paths if needed.

Open your DAW or rescan plug-ins, then insert **BP Piano** by **Blind Producers** on an instrument track.

## Keyboard and screen readers

On Windows, Prism sends preset names and errors to NVDA or JAWS, with Windows UI Automation as a fallback. Previous and Next interrupt the previous announcement. On Mac, VoiceOver handles announcements.

A new instance opens on **Piano**. Reopening its editor returns to the last tab and leaves keyboard focus with the host. Each instance saves its tab with the project.

On the tab strip, use Left and Right to switch between **Piano**, **Mix**, **FX**, **Reverb** and **Tape**. Tab and Shift-Tab cycle through the preset browser, the selected tab and the controls on that page. VoiceOver lists the five tabs as radio buttons in the Tabs group.

| Group | Controls |
| --- | --- |
| Piano → Tone | Model, Velocity curve, Hammer hardness, String decay, Damper release, Sympathetic resonance |
| Piano → Voicing | Unison detuning, Lid position, Felt layer, Hammer wear, Soundboard resonance |
| Piano → Tuning | Concert A, Tuning stretch, String stiffness, Wide tuning |
| Piano → Pedals | Sustain pedal, Sostenuto pedal, Soft pedal |
| Piano → Strike | Attack detail, Strike coupling, Close action |
| Piano → Action | Mechanical noise, Action tone, Cabinet, Key press, Key return, Hammer noise, Damper noise, Pedal down, Pedal up |
| Mix → Master | Output, Stereo width |
| Mix → Microphones | Close mic, Player mic, Body mic, Room mic, Mic distance, Mic orientation |
| FX → Delay | Delay mix, Delay sync, Delay division or Delay time, Feedback, Ping-pong, Ping-pong width, Delay low cut, Delay high cut |
| FX → Chorus | Chorus mix, Chorus depth, Chorus rate |
| FX → Tremolo | Tremolo depth, Tremolo rate |
| FX → Auto-pan | Pan depth, Pan rate |
| FX → Reverse | Reverse mix, Reverse length, Reverse low cut, Reverse high cut |
| Reverb → Space | Reverb, Reverb type, Decay, Pre-delay |
| Reverb → Shape | Size, Diffusion, Early reflections, Modulation |
| Reverb → Return | Reverb low cut, Reverb high cut, Reverb width, Shimmer level |
| Tape → Machine | Tape speed, Saturation, Compression, Bias, Head bump |
| Tape → Motion | Tape wow, Wow rate, Tape flutter, Flutter rate, Irregularity |
| Tape → Condition | Cassette, Tape age, Dropout depth, Dropout density |
| Tape → Playback | Tape noise, Tape tone, Tape mix |
| Tape → Noise | Vinyl hiss, Hiss tone, Noise low cut, Follow |
| Tape → Crackle | Vinyl crackle, Crackle density, Crackle tone, Pop size |

| Slider key | Action |
| --- | --- |
| Tab or Shift-Tab | Move forward or backward, wrapping at either end |
| Up or Right | Increase by one step |
| Down or Left | Decrease by one step |
| Shift and an arrow | Adjust by a tenth of a step |
| Page Up or Page Down | Adjust by ten steps |
| Home or End | Set the minimum or maximum |
| Backspace or Delete | Restore the slider’s default |
| Return | Type a value, then press Return to apply or Escape to cancel |

Tape speed steps through 3.75, 7.5, 15 and 30 inches per second, including with Shift. Press Return to enter one of those speeds.

**Library**, **Presets**, **Model**, **Reverb type**, **Delay sync** and **Delay division** are pop-up buttons. Down or Right selects the next item. Up or Left selects the previous item. Home and End go to the first and last items. Page Up and Page Down move by ten items. Press Return, Shift-M or Shift-F10 to open the menu. Space stays available to the host on these controls.

Space or Return toggles **Wide tuning**, **Close action** and **Ping-pong**.

Most controls move by 1. Wow rate and Flutter rate move by 0.1 Hz, or 0.01 Hz with Shift. Noise low cut moves by 10 Hz, or 1 Hz with Shift.

For Reverse length, enter 1 bar, 2 beats, 1 beat, 1/8 or 1/16. For numeric sliders, enter numbers without units. Both decimal points and commas work. Tab applies the value and moves to the next control. The editor leaves Command, Control and Option shortcuts to the host. You can also click a value to edit it or double-click the slider track to reset it.

## Presets

The preset browser comes first in the window and in VoiceOver. Its controls are **Preset menu**, **Previous**, the current preset name, **Next**, **Favorite**, **Search**, **Library** and **Presets**.

BP Piano keeps its library in **Documents → BLIND PRODUCERS PLUGINS → BP Piano**. The 13 included sounds go directly in **Factory**. Saved and imported presets go directly in **User**. To restore missing sounds, run the installer again and select **Factory presets**.

| Model | Factory presets |
| --- | --- |
| Grand | Concert Grand, Amber Studio, Blue Hour, Glass Arpeggios, Salotto |
| Vintage Upright | Walnut Upright, Last Train, Side B, Worn Cassette |
| Intimate Felt | Quiet Letters, Winter Window, Paper Lanterns, Northern Lights |

**Concert Grand** restores the sound of a new instance. Loading a preset keeps your current tab and pedal positions. The project saves the sound itself, including both Delay time and Delay division. You can move or delete the preset file without changing the project.

### Browse presets

- **Previous** and **Next** wrap through the filtered list. The current preset name stays visible when a filter hides it from the list.
- **Favorite** marks the current preset with a filled star. Press Space or Return to add or remove it from Favorites across projects.
- **Search** filters names as you type. Escape clears the search. Return moves to **Presets**.
- **Library** offers All, Factory, User and Favorites.
- On **Presets**, use the arrow keys to load a sound. Press Return to open the list. Choose the selected preset again to discard edits.

### Preset menu

On the **Preset menu** button, press Return, Space, Shift-M or Shift-F10.

- **Save** opens the preset name field. Type a unique name and press Return to save or Escape to cancel.
- **Import** adds a `.bppreset` file to User and loads it. The filename becomes the preset name.
- **Export** writes the current sound to a new `.bppreset` file.

## Playing

BP Piano accepts MIDI notes 21–108 on all channels. All channels share the pedals.

| MIDI | Pedal | Effect |
| --- | --- | --- |
| CC64 | Sustain | Lift the dampers gradually. Press again to catch a fading note. |
| CC66 | Sostenuto | Hold only the notes already down when you press the pedal. |
| CC67 | Soft | Soften new strikes. |

With sustain down, a soft repeat lets the earlier strike keep ringing. If you lift the pedal while holding the key, both strikes ring until you release the key. Damping eases towards the treble. The top 20 keys ring freely after release. Pedal positions are temporary. Project state stores all other settings.

### Piano models

**Model** is the first control in **Piano → Tone**. The project saves the selection. New instances start on Grand.

| Model | Sound |
| --- | --- |
| Grand | The original stereo grand with a clear attack and long sustain. |
| Vintage Upright | A narrower sound, a woody attack and gentle beating between the strings. |
| Intimate Felt | A close upright with a felt strip, a softer attack and audible key movement. |

**Unison detuning** defaults to 100% for each model. Try 75% for a steadier Vintage Upright or 125% for more movement. Strike the key again to hear the change.

Switching models keeps your controls and effects settings. Held notes keep their original string tuning and decay as the cabinet and microphone sound changes. The sliders adjust each model’s built-in voicing. At 0% **Felt layer**, Intimate Felt still has its felt strip.

### Tone

- **Velocity curve** changes how the keyboard responds. Raise it above 100% for a quieter response at the same velocity.
- **Hammer hardness** changes the brightness of a strike.
- **String decay** controls how long a held note rings.
- **Damper release** sets how long damped strings ring after you release a key. Raise it for a gentler release.
- **Sympathetic resonance** controls how strongly other open strings respond. Hold the sustain pedal to hear the full effect.

### Voicing

**Unison detuning**, **Felt layer** and **Hammer wear** affect new strikes. **Lid position** and **Soundboard resonance** also change notes already ringing.

| Control | Default | What changes |
| --- | --- | --- |
| Unison detuning | 100% | Lower it for steadier notes or raise it for more beating, especially in the bass. |
| Lid position | 100% | Lower it to soften the direct treble and hear more of the sound reflected inside the case. |
| Felt layer | 0% | Soften the hammer contact and shorten the upper overtones for a more intimate sound. |
| Hammer wear | 0% | Bring out a harder attack and brighter upper overtones, especially on stronger strikes. |
| Soundboard resonance | 0% | Add body resonance to the sound already present in the fitted piano. |

For a soft felt sound, try Felt layer at 90%, Lid position at 40% and Soundboard resonance at 24%. For a brighter, worn grand, try Hammer wear at 90%, Unison detuning at 180% and Soundboard resonance at 60%. Start each example from the defaults.

### Tuning

**Wide tuning** increases the effect of Tuning stretch and Unison detuning above 100%. The slider limits stay at 150% and 200% respectively. With Wide tuning on, each maximum has the effect of 350%. For an old upright, try Vintage Upright with Wide tuning on, Tuning stretch at 125% and Unison detuning at 165%.

**Concert A** defaults to 440 Hz. **Tuning stretch** adjusts the bass and treble offsets. **String stiffness** changes the spacing of the overtones. Play a new note to hear changes to the tuning, hammer, attack or string decay.

### Strike

**Attack detail** sets the short hammer and soundboard resonances at the start of a note. **Strike coupling** lets the motion of a ringing string affect the next strike on that key. At 0%, strikes are independent. At higher values, the timing of the repeat affects its strength. The earlier strike keeps ringing.

**Close action** adds occasional key and damper sounds. Firm strokes can produce a soft knock. A quick lift after holding a note can bring out the key return, especially with sustain down. Slow lifts stay quiet. Nearby releases share one chance to sound. **Salotto** uses this setting.

### Action

**Mechanical noise** sets the overall level of the action. **Action tone** shifts the balance from low thumps to brighter taps. Changes apply to the next movement.

- **Key press** and **Key return** control the sounds of a key moving down and springing back. Release velocity affects the return.
- **Hammer noise** adds the short tap of the action at impact. **Cabinet** adds a lower knock when you play a key or move the sustain pedal.
- **Damper noise** sounds when a damper returns to the strings. Sustain and sostenuto can delay that contact. The top 20 keys have no dampers.
- **Pedal down** and **Pedal up** set the two directions of sustain pedal travel. A continuous pedal can produce quieter movements than a switch.

The uprights have built-in key, hammer, damper and cabinet sounds. Their sliders add to those sounds. On Intimate Felt, softer strikes also reduce the key, hammer, cabinet and release sounds. Pedal noise follows pedal movement. Set **Mechanical noise** to 0% to mute the entire action. To hear the additional sounds, set Key press and Damper noise to 100%, Hammer noise to 90%, Cabinet to 80% and Mechanical noise to 105%.

### Mix

**Output** sets the level after all effects. New instances start at +2 dB. The factory presets share the same level adjustment, 5 dB below the original release. Existing projects and user presets keep their saved Output setting. **Stereo width** at 0% sums the output to mono, including the effects.

#### Microphones

The four sliders blend modelled stereo perspectives. The default is Close mic alone at 100%. To hear one perspective, turn the other three down to 0%. The mixer compensates for the shared signal when you combine microphones.

| Microphone | Sound |
| --- | --- |
| Close mic | Direct attack on Grand, with some cabinet and action sound on the uprights |
| Player mic | More key movement and short reflections from the rim |
| Body mic | More soundboard resonance and less treble |
| Room mic | Softer direct sound and early wall reflections |

Raise **Mic distance** to hear more reflections relative to the direct sound. **Mic orientation** sets the stereo direction before effects. At 0° it keeps the original channels, at 90° it sums them to mono and at 180° it swaps them. Reverb adds a separate tail to the microphone mix.

### FX

All five effects start off. The microphone mix passes through chorus, tremolo, auto-pan, delay and reverse. Reverb receives the full FX signal. Tape follows reverb, then the master width and output controls apply.

- **Delay mix** adds echoes. When **Delay sync** is set to **Sync**, **Delay division** follows the host tempo and defaults to a dotted eighth note. Choose **Free** to set **Delay time** from 10 to 2,000 ms. Switching between them preserves both settings. The plug-in uses 120 BPM until the host sends a tempo and supports 30–500 BPM.
- **Ping-pong** plays a pair of echoes even at 0% **Feedback**. Raise feedback to repeat the pair. With ping-pong off, feedback repeats individual echoes.
- **Ping-pong width** at +100% sends the first echo left and the second right. At −100% the right side goes first. At 0% both echoes play in the centre.
- **Delay low cut** and **Delay high cut** filter the echoes on each pass. Set low cut to 0 Hz and high cut to 20,000 Hz to bypass both filters.
- **Chorus mix** blends in a delayed copy of the piano. **Chorus depth** and **Chorus rate** set how far and how fast its pitch moves.
- **Tremolo** varies the volume. **Auto-pan** moves the sound between the left and right channels. Each has its own depth and rate.

#### Reverse

**Reverse length** steps from 1 bar through 2 beats, 1 beat, 1/8 and 1/16. The default is 1 beat. The effect plays the previous interval backward while recording the next one. At 120 BPM with a length of 1 beat, each interval lasts half a second.

**Reverse mix** blends the reversed audio with the forward signal. At 0% the effect is off. At 100% you hear only the reversed audio, so the first interval is silent. **Reverse low cut** and **Reverse high cut** filter only the reversed audio.

During playback, Reverse follows the host’s musical position when available. Beats are quarter notes. The bar setting follows the time signature, defaults to 4/4 and has a 16-second limit.

### Reverb

**Reverb** sets the level of the reflections. The default is **Original** at 20%.

- **Reverb type** selects Original, Studio, Wooden room, Concert hall, Plate, Chamber, Church, Ambient or Shimmer.
- **Decay** scales the tail length for the selected space. Raise **Pre-delay** to leave up to 250 ms between the strike and the reverb.
- **Size** changes the spacing of reflections. **Diffusion** blends them into a denser tail. **Early reflections** sets the level of the first arrivals. **Modulation** adds pitch movement to the tail. Ambient and Shimmer have a slight drift even at 0% to reduce ringing.
- **Reverb low cut**, **Reverb high cut** and **Reverb width** affect only the return. At 0% width the return is mono. **Shimmer level** sets the octave above the piano in Shimmer mode.

### Tape

**Tape mix** blends the tape signal with the piano after reverb. At 0% it bypasses the tape machine, pitch drift, dropouts and tape noise. Vinyl hiss and crackle remain independent. Tape mix defaults to 100% with neutral settings.

#### Machine

- **Tape speed** changes the frequency response without transposing the piano. Choose 3.75 or 7.5 inches per second for a softer top end, 15 for the original response or 30 for a brighter one.
- **Saturation** rounds off peaks and adds harmonics. **Compression** reduces the difference between soft and loud passages. Both channels share the same compression gain.
- **Bias** adjusts treble and saturation. Negative values brighten the sound and increase drive. Positive values soften it.
- **Head bump** adds a bass resonance. Its centre frequency rises with tape speed.

#### Motion

**Tape wow** and **Tape flutter** set the depth of slow and fast pitch changes. **Wow rate** ranges from 0.1 to 2.5 Hz and **Flutter rate** from 3 to 16 Hz. Set **Irregularity** to zero for a steady cycle or raise it to mix in other speeds.

#### Condition

**Cassette** blends in a narrower frequency response, saturation and compression. **Tape age** darkens the recording and lengthens worn patches. **Dropout depth** sets how far the treble and volume dip during each patch. **Dropout density** sets how often patches occur. Setting either dropout control to zero stops new dropouts.

#### Playback

**Tape noise** adds a fluctuating stereo hiss. Raise **Tape tone** to brighten it. Tape motion and noise stay off until you raise their individual levels.

For a starting point, set Saturation to 58%, Compression to 36%, Bias to 12% and Head bump to 40% at 15 inches per second. For a worn cassette, try 7.5 inches per second, Cassette at 95%, Tape age at 58%, Dropout depth at 53% and Dropout density at 47%.

#### Noise

**Vinyl hiss** swells slightly once per simulated record revolution. Raise **Hiss tone** for a brighter sound. **Noise low cut** removes low frequencies from vinyl hiss, crackle and tape noise.

**Follow** controls how tape noise, vinyl hiss and vinyl crackle respond to the piano and its effects. At 0% (the default), they continue between notes while the host processes audio. At 100%, they fade to silence with the sound. At 50%, they fall to half their usual amplitude in quiet passages. Older projects and presets load with Follow at 100%.

#### Crackle

**Vinyl crackle** sets the level. **Crackle density** changes how often you hear ticks and clusters. **Crackle tone** softens or sharpens the clicks. Raise **Pop size** to give louder pops more weight.

## How it works

The engine calculates each string’s vibration as a sum of damped modes. Closely spaced modes produce beats and a changing decay rate. A separate bank of 352 resonators responds to the notes and pedal position. The model uses a nonlinear felt contact curve to shape the hammer response.

The three models share the grand’s fitted resonances and attack data. The uprights change the bass string stiffness, tuning, decay, hammer contact, cabinet resonances and microphone response. They add companion strings to the strongest low partials.

The fitting tools analyzed 30 recorded pitches at 16 velocities from Alexander Holm’s [Salamander Grand Piano](https://sfzinstruments.github.io/pianos/salamander/). Keys between the recorded pitches use the nearest set of modes with pitch and stiffness adjustments.

For the attack, the fitter estimates 288 resonances per pitch below C6, 352 from C6 and 448 from D♯7. The model stores each resonance’s frequency, damping, start time and stereo gains. The resonances start at different times during the first 70 milliseconds. They fade into the sustained strings over the rest of the 139-millisecond attack at the reference pitch.

Each mechanical sound uses two brief bursts of noise to excite four damped resonances. The microphone model combines the stereo piano, action, soundboard and filtered reflections. The four perspectives share one set of strings. High treble notes can fade sooner than the recorded tails, especially C8.

The design draws on [modal piano synthesis](https://home.mit.bme.hu/~bank/publist/taslp10.pdf), [hammer measurements](https://www.acs.psu.edu/drussell/publications/pianohammer.pdf) and [sustain-pedal modelling](https://home.mit.bme.hu/~bank/publist/dafx08ped.pdf). See [NOTICE.txt](NOTICE.txt) for the recording credits, changes and third-party licenses.

Voicing uses the measured spacing of long-lived modes for unison detuning. The felt layer changes the strike spectrum, contact filtering and high-frequency decay. The lid and soundboard are approximations using short filtered reflections and 16 damped resonances. The model processes them before reverb, tape and noise. Each model balances the left and right channels by key and strike velocity.

The tape model uses stereo compression, 4× oversampled saturation, speed-dependent filtering and short losses of tape contact. It approximates the sound of a tape machine. For background on record and playback heads, see [Real-Time Physical Modelling for Analog Tape Machines](https://dafx.de/paper-archive/2019/DAFx2019_paper_3.pdf).

The reverb uses eight delay lines in a [feedback delay network](https://www.dsprelated.com/freebooks/pasp/FDN_Reverberation.html). Each space has its own delay lengths, damping and decay.

[Development roadmap](ROADMAP.md)

## Build from source

Use Xcode command line tools, CMake 3.25 or newer and Ninja on an Apple silicon Mac.

```sh
git submodule update --init JUCE
cmake -S . -B build-bp -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-bp --target BPPiano BPPianoAU_AU
installer/macos.sh
```

The Mac installer in `dist` contains `build-bp/VST3/Release/BP Piano.vst3`, `build-bp/BPPianoAU_artefacts/Release/AU/BP Piano.component` and the files from `presets`.

On Windows, use Visual Studio 2022 with the C++ desktop tools, CMake and Inno Setup 6.3 or later. CMake downloads the Prism 0.18.4 x64 release and verifies its SHA-256 checksum. Run these commands in PowerShell.

```powershell
git submodule update --init JUCE
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DBP_VERSION=1.0.7
cmake --build build --config Release --target BPPiano
& "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" /DAppVersion=1.0.7 installer\windows.iss
```

JUCE 8.0.18-security supplies the shared editor, denormal handling and binary embedding for `data/Modes.bin`. The Steinberg VST3 wrapper merges note events and automation points at their sample offsets. CMake fetches SDK 3.8.0 build 66 unless you set `VST3_SDK` to an existing SDK directory.

### Preset files

Version 1 starts with the line `BP Piano 1`. Each subsequent line contains a decimal VST3 parameter ID and its normalized value from 0 to 1, separated by a space. Each ID from 0 to 91 appears once except for the three pedals, IDs 13–15. The order is independent of the editor layout. The filename supplies the name.

Version 2 starts with `BP Piano 2` and adds ID 92 for Wide tuning. Version 3 starts with `BP Piano 3` and adds ID 93 for Close action. New presets use `BP Piano 4`, which adds ID 94 for Follow. Earlier versions load with Follow at 100% and any missing switches off.

### Verify the build

Install the factory presets before running the Mac editor test. The Python checks need NumPy and SoundFile. The host renders offline. The editor test checks the macOS accessibility tree and keyboard focus in a hidden window. Spoken VoiceOver output needs a separate listening test.

```sh
cmake --build build-bp --target validator host render editor_test unit_test
build-bp/unit_test "$PWD/build-bp/BPPianoAU_artefacts/Release/AU/BP Piano.component"
plugin="$PWD/build-bp/VST3/Release/BP Piano.vst3"
build-bp/bin/Release/validator "$plugin"
mkdir -p build-bp/screens
build-bp/editor_test "$plugin" build-bp/screens
python3 tests/bank.py "$plugin" build-bp/screens
python3 tests/check.py "$plugin"
```

The editor test uses the local library and removes its temporary user preset after a successful run. It captures the five pages and the project state for each factory preset. The bank check compares those states with the source files and renders the same MIDI passage through each sound.

To check for sample-identical output, set `reference` to a VST3 built from the same voicing with the same compiler and run `python3 tests/parity.py "$reference" "$plugin"`. The first CPU figure is the reference. Each figure is the median of five runs and measures processing thread time as a percentage of rendered duration.

### Automatic releases

Each push to `main` starts the [release workflow](.github/workflows/release.yml). It builds both installers on clean runners, tests component selection and validates the installed plug-ins. The Mac job checks keyboard navigation, accessibility and offline renders of the factory presets. It tests the installed Audio Unit directly and runs Apple’s validator when the system lists the instrument.

After both jobs pass, GitHub publishes a regular release with the PKG and EXE. The notes list commit subjects from the push. The first commit on the main line was 1.0.0. Each subsequent first-parent commit increments the patch number, rolling over to the next minor version after 99. A push with multiple commits produces one release at the newest version. Rerunning the workflow keeps the same version and leaves published releases intact.
