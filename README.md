# Spectral Painter

A native C++ instrument with freehand brushes and a four-second looping spectrogram. The iPlug2 standalone uses IGraphics and NanoVG. The original AppKit build is also available on macOS.

Drag across the canvas and press **Space** or click **Play**. A horizontal line holds a tone, a rising line sweeps upward, and stacked lines play together. Time runs left to right. The vertical axis is logarithmic from 55 to 7,040 Hz. Brighter pixels sound louder. You can keep drawing during playback.

Right-drag or Control-drag to erase. **⌘Z** on Mac or **Ctrl+Z** on Windows undoes a stroke or Clear. **Stop** returns to the beginning. The painting lives in memory and disappears when the window closes.

## Brushes

**Plain** draws a single soft stroke. **Chord** paints 2–12 notes together, including the root at the cursor. Hover to preview the notes. Use **−** and **+** to change the count and enter each interval in semitones above the root. Press Return or click the canvas to commit an edit. The default **4, 7** makes a major triad. Try **3, 7** for minor or **7, 12** for a fifth and an octave.

The root moves freely with the cursor. For an interval of `s` semitones the target frequency is `cursor Hz × 2^(s/12)`. The logarithmic display makes that a constant vertical offset at every pitch. Fractional intervals (0.001–84 semitones) use the same soft brush between bands. The synth still has 48 bands per octave, so very close notes blend together. Notes above the top edge drop out until they return to range.

Each chord stroke is one undo step. Erasing uses the selected brush, so switch to Plain to erase individual lines. Changing intervals affects future strokes.

## Build and launch the iPlug2 standalone

Use CMake 3.20 or newer and Xcode on Mac. The first configure fetches a pinned iPlug2 archive, verifies its SHA-256 checksum and extracts it under the build directory. For an offline build, add `-DIPLUG2_DIR=/absolute/path/to/iPlug2` to the configure command. The tested revision is `04619fa22e87946e4a01a95dff5b0c7fb4d91f2b`.

```sh
cmake -S . -B build-release -DSPECTRAL_IPLUG=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
cmake --build build-release --parallel
ctest --test-dir build-release --output-on-failure
open build-release/out/SpectralPainter.app
```

The app uses Metal on macOS. Drag the bottom-right corner to scale the editor. Open Preferences to change audio devices. The build creates a locally signed development app. No DAW installation or plugin SDK is needed. CMake may report missing optional plugin SDKs during configuration.

## Windows setup

The Windows build uses iPlug2's OpenGL renderer and is still untested. Install Git for Windows and Visual Studio 2022 or its Build Tools with **Desktop development with C++**. Include the MSVC x64 tools, a Windows SDK and CMake 3.21 or newer. The first configure downloads iPlug2 automatically. No separate plugin SDK is needed.

Open Developer PowerShell for VS 2022 and run the following commands. If you've already cloned the repository, start in its root and skip the first two lines.

```powershell
git clone https://github.com/djr5851/spectralpainter.git
Set-Location spectralpainter
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -DSPECTRAL_IPLUG=ON
cmake --build build-win --config Release --parallel
ctest --test-dir build-win -C Release --output-on-failure
.\build-win\out\SpectralPainter.exe
```

## Original Mac app and offline tests

The original build remains available without downloading the SDK. It uses AppKit and AVAudioEngine. With iPlug2 enabled both apps can be built side by side.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
cmake --build build --parallel
ctest --test-dir build --output-on-failure
open "build/Spectral Painter.app"
```

The Mac audio test exercises AVAudioEngine offline and needs access to macOS audio components. The portable tests can run independently with `ctest --test-dir build -R '^core$'`.

## Design

- `core/Painting.*` stores 1,024 time columns and 337 pitch bands at 48 steps per octave. Brush strokes interpolate between input events. A single editor thread owns the stroke history and writes lock-free intensity cells. The audio thread reads only the column it needs.
- `core/Synth.*` performs additive synthesis. Each band has a phase-continuous sine oscillator. Gains ramp between columns and a smooth saturator bounds the mix. Silent bands skip waveform evaluation. The render callback takes arbitrary block lengths and uses no locks or heap allocations.
- `editor/Ink.h` maps brush intensities to premultiplied RGBA pixels for both apps. It updates just the CPU pixels touched by a stroke.
- `native/Editor.cpp` implements the C++ IGraphics editor. `native/Texture.h` isolates the NanoVG calls. Edits are coalesced into one full texture upload per edited frame. The playhead and brush preview draw over the cached texture.
- `native/Instrument.cpp` owns the painting independently of the editor and prepares the synth at the device sample rate. The audio callback copies mono samples to the connected outputs using fixed-size scratch space.

## Scope and dependencies

The target currently builds a standalone app. VST3, AU, MIDI triggering, project state and host sync are future work. Closing the app discards the painting.

The standalone uses [iPlug2](https://github.com/iPlug2/iPlug2) and its bundled rendering and audio libraries. The build collects notices in `Notices.txt` inside the Mac bundle and alongside the Windows executable. The editor uses a system font and no WebView.
