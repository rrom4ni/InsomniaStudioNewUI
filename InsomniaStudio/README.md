# Insomnia Studio

A vocal processing VST3 for FL Studio (and any other VST3 host), built with JUCE 8. Rack-style interface with brushed-metal plates, glowing knobs and LED meters, and a **changeable colour scheme** (default: black, midnight blue and baby blue).

One plugin, ten slots, ten effects. Put any effect in any slot, in any order.

| Effect | What it does |
|---|---|
| **Noise Gate** | Cleans background noise out of vocal takes: threshold, range (how far the noise is turned down), attack, hold, release, *hysteresis* (stops chattering on breaths and tails) and a sidechain high-/low-pass so rumble and hiss do not open it. Gain-reduction meter and a live gate curve. No look-ahead, so no latency - use a short attack. |
| **Dynamic EQ** | **7 bands** (low shelf, 5 bells, high shelf). Each band has a *Dyn* amount that makes its gain only act when the signal in that band gets loud (threshold / attack / release). Drag the band handles on the graph, scroll the mouse wheel for Q. **Solo / audition** lets you hear exactly which frequencies you are working on (see below). |
| **Compressor** | Soft-knee, peak or RMS detection, sidechain high-pass, parallel Mix, makeup, gain-reduction meter. |
| **De-esser** | Band-pass detector, split-band or wide reduction, range, attack/release, *Listen* to hear the detected band. |
| **Reverb** | 8-line feedback delay network with diffusion, size, decay (0.2-10 s), pre-delay, damping, low/high cut, width, modulation. |
| **Chorus** | 1-6 detuned voices, rate, depth, base delay, stereo spread, feedback, low/high cut on the wet signal, mix. |
| **Flanger** | Sine/triangle LFO, signed feedback, stereo phase offset, mix. |
| **Convolver** | Real partitioned convolution. Load your own impulse response (WAV/AIFF/FLAC) or use the built-in hall. The IR is saved inside the preset/project. **Reverse** flips the impulse response (the waveform on screen is mirrored too) so the reverb *swells up* after the vocal instead of fading away - the classic "ghost vocal" effect. |
| **Delay** | Stereo or ping-pong, free time or tempo-synced to the host BPM (1/2 ... 1/16 triplet), filtered feedback. |
| **Limiter** | Look-ahead brick-wall limiter (stereo linked): ceiling, input gain, release. The ceiling can not be exceeded. It looks ahead ~2 ms, so the plug-in reports that as latency to the host (see below). |

## The interface

The window is resizable (drag the corner; it keeps its proportions). Everything is in one header and three tabs:

* **Header** - logo, **preset box** (arrows step through presets, the name opens the preset browser, *Save* and *Menu* on the right), the **chain strip** and the tab buttons.
  * *Chain strip* - the ten slots in processing order. Click a slot to edit it, click the lamp under it to switch that effect on or off, use the small **arrows** under a slot to move it left or right in the chain, click an empty `+` slot to get the effect picker, and right-click or double-click any slot to change or clear its effect.
  * **Bypass** bypasses the whole plug-in. **Colours** opens the colour-scheme menu (below).
* **Simple** - one plate per effect in your chain with its main knob and an on/off lamp. Double-click a plate to open it in Advanced.
* **Advanced** - the full editor for the selected slot (display, all knobs, effect picker). The right-hand **Levels** panel shows input/output LED meters and the input and output gain knobs.
* **Import** - bring in premade FL Studio `.fst` presets, keep a library, and save new presets.

The preset browser has search, banks, favourites, *Save as...* and *Import...*.

### Colour schemes

Press **Colours** in the header. Seven ready-made schemes - **Midnight** (default: black, midnight blue, baby blue), Ember, Violet, Emerald, Crimson, Gold, Steel - and **Custom colour...**, where you pick one accent colour and the whole interface (metal, wells, meters, displays) is tinted to match.

The choice is a personal setting, not part of a preset or project: it is stored in `%APPDATA%\Insomnia Studio\interface.txt` and is the same in every instance of the plug-in. Delete that file to go back to the default. Changing colours never changes the sound.

The interface font is *Barlow Condensed* (SIL Open Font License 1.1, embedded in the plug-in; licence text in `Resources/Fonts/OFL.txt`).

## Solo / audition in the EQ

Solo is only for listening. It is never saved in a preset, and it switches itself off when you change the chain, load a preset or close the window.

* **Solo band** button (next to the band numbers) - you hear only the frequency region of the selected band: the low end for band 1, the top end for band 7, a band-pass around the band's frequency (width follows its Q) for bands 2-6. It follows the band as you select another one or move its handle.
* **Ctrl/Cmd + click a band handle** - the same, straight from the graph. Click again to turn it off.
* **Hold Shift and press / drag on the graph** - *audition*: you hear a narrow slice of the sound at the pointer, at any frequency, so you can sweep to find a harsh or boomy spot. Scroll the wheel while holding to make the slice narrower or wider. Let go and you are back to normal.

The solo listens to the signal that enters the EQ (before the band boosts and cuts).

## Latency (limiter)

The limiter looks ahead by about 2 ms so it can turn peaks down *before* they happen. The plug-in tells the host how many samples that is (95 at 48 kHz); FL Studio compensates automatically, so tracks stay aligned. The delay is the same whether the limiter is on, switched off, or the whole plug-in is bypassed, so nothing shifts when you toggle things. Without a limiter in the chain the plug-in has zero latency.

## Importing and saving presets

**Import tab -> drop preset files (or a whole folder) onto the window**, or use *Choose preset files...* / *Import a folder...*.
Each imported file becomes a preset in your library (bank *My presets*, or the bank you pick) and a copy of the original file is kept in `ImportedFST`.
*Save current as...* (Import tab, or *Save as...* in the preset browser) stores the current chain as a preset.

Where things are stored (`%APPDATA%\Insomnia Studio\` on Windows):

```
Presets\        *.insomnia   your saved/imported presets (plain XML, safe to back up or share)
ImportedFST\    copies of the files you imported (+ "import report" .txt files for files that could not be converted)
favorites.txt
```

### Presets made by Insomnia Studio

`.fst` files saved from this plug-in (FL Studio's preset menu -> *Save preset*), and `.insomnia` files, are restored exactly. The importer finds the plug-in state inside the file whether it is stored plain, as JUCE binary XML, or base64-wrapped.

### Presets made by OTHER plug-ins (conversion)

Another plug-in's preset is not an Insomnia preset, so it is *converted*: the importer looks inside the file for **named settings** and maps the ones it recognises onto Insomnia effects. It reads settings stored as XML, JSON, JUCE binary XML or `name = value` text, also when they are inside gzip/zlib, base64 or UTF-16 wrappers, an `.fxp`/`.fxb` chunk or a `.vstpreset`. Examples of what it recognises: compressor threshold / ratio / attack / release / knee / makeup, gate threshold / range / hold, reverb size / decay / pre-delay / damping / mix, delay time / feedback / ping-pong, chorus and flanger rate / depth / voices, limiter ceiling, and EQ band frequency / gain / Q (bands are placed on the nearest of the 7 Insomnia bands).

How to read the result:

* The **import log** says which effects were created and exactly which values were carried over, which settings were left out, and which values were skipped because they did not fit (for example a bare `0.5` with no unit - Insomnia will not guess whether that is dB, ms or a 0-1 knob position).
* Converted presets show a **CONV** badge in the library. Treat them as a *starting point*: the original plug-in's sound can not be reproduced exactly, so check the result by ear.
* The chain keeps the order in which the effects appear in the file.

What can **not** be converted: plug-ins that keep their settings in a private binary layout or encrypt them, and `.fxp` programs that are just a list of unnamed numbers. For those the log says so honestly, nothing is imported, and a technical report (`... - import report.txt`: what wrappers were found, readable strings, any named values) is saved in `ImportedFST`. Send that report together with the original file to have a dedicated converter for that plug-in written.

### Presets saved by earlier versions

Version 1.0 presets and sessions (4-band EQ) load in version 1.1: the four old bands move to bands 1, 3, 5 and 7, the new bands start flat.

## Building

### Windows (what you need for FL Studio)

**Option A - let GitHub build it (no software to install).** Create a GitHub repository, push this folder to it, open the *Actions* tab, wait for the *Build* run, and download the **InsomniaStudio-win64-vst3** artifact (a zip containing `Insomnia Studio.vst3`).

**Option B - build locally.** Install Visual Studio 2022 (workload *Desktop development with C++*), CMake and Git, then double-click `build_windows.bat`. It builds, and offers to install, the plugin.

### Install in FL Studio

1. Copy the whole `Insomnia Studio.vst3` folder to `C:\Program Files\Common Files\VST3\`.
2. FL Studio: **Options -> Manage plugins -> Find plugins** (start scan).
3. Add it from the plugin database (*Installed -> Effects -> Insomnia Studio*) or from a mixer insert's slot menu.

### Linux / macOS

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target InsomniaStudio_VST3 --parallel
```
(Linux needs the usual JUCE dependencies: ALSA, X11, Xrandr, Xinerama, Xcursor, FreeType, fontconfig, OpenGL headers.)

## Tests

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DINSOMNIA_BUILD_TESTS=ON
cmake --build build --target InsomniaTests InsomniaSnapshot
./build/InsomniaTests_artefacts/Release/InsomniaTests       # 137 DSP / state / preset / import / converter checks
./build/InsomniaSnapshot_artefacts/Release/InsomniaSnapshot out/   # renders every screen to PNG
```

## Layout of the source

```
Source/FxSpec.h            effect types + parameter tables (ranges, units, defaults)
Source/Effects.h           all DSP
Source/PluginProcessor.*   host parameters, chain processing, state, convolver IRs
Source/PresetManager.*     preset library, favourites, save, .fst import
Source/Converter.*         converts presets of other plug-ins (reads named settings, maps them to Insomnia effects)
Source/FactoryPresets.h    built-in presets
Source/PluginEditor.*      main window and tabs
Source/UI/Theme.h          colour schemes (switchable at run time), fonts, brushed metal / screws / LED / glow drawing helpers
Source/UI/*.h              look-and-feel, knobs and meters, EQ display (solo / audition), chain strip, effect visuals, preset browser, import page
Resources/Fonts/           Barlow Condensed (OFL), embedded at build time
```

## Licence note

Insomnia Studio uses [JUCE](https://juce.com), which is available under the AGPLv3 or a commercial licence. Using the plugin yourself is fine; if you distribute it you must either release the source under the AGPL or get a JUCE licence. VST is a trademark of Steinberg Media Technologies GmbH.
