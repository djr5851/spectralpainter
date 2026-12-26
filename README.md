# Spectral Painter

A standalone native Mac instrument with freehand brushes and a four-second looping spectrogram.

Drag across the canvas and press **Space** or click **Play**. A horizontal line holds a tone, a rising line sweeps upward, and stacked lines play together. Time runs left to right. The vertical axis is logarithmic from 55 to 7,040 Hz. Brighter pixels sound louder. You can keep drawing during playback.

Right-drag or Control-drag to erase. **⌘Z** undoes a stroke or Clear. **Stop** returns to the beginning. The painting lives in memory and disappears when the window closes.

## Brushes

**Plain** draws a single soft stroke. **Chord** paints 2–12 notes together, including the root at the cursor. Hover to preview the notes. Use **−** and **+** to change the count and enter each interval in semitones above the root. Press Return or click the canvas to commit an edit. The default **4, 7** makes a major triad. Try **3, 7** for minor or **7, 12** for a fifth and an octave.

The root moves freely with the cursor. For an interval of `s` semitones the target frequency is `cursor Hz × 2^(s/12)`. The logarithmic display makes that a constant vertical offset at every pitch. Fractional intervals (0.001–84 semitones) use the same soft brush between bands. The synth still has 48 bands per octave, so very close notes blend together. Notes above the top edge drop out until they return to range.

Each chord stroke is one undo step. Erasing uses the selected brush, so switch to Plain to erase individual lines. Changing intervals affects future strokes.

## Build and launch

Use Xcode or Apple Command Line Tools and CMake 3.20 or newer. From this directory, run

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
cmake --build build --parallel
ctest --test-dir build --output-on-failure
open "build/Spectral Painter.app"
```

The default Makefile build signs the bundle locally for development. The Mac audio test runs offline and needs access to macOS audio components. The portable tests can run independently with `ctest --test-dir build -R '^core$'`.

## Design

- `core/Painting.*` stores 1,024 time columns and 337 pitch bands at 48 steps per octave. Brush strokes interpolate between input events. A single editor thread owns the stroke history and writes lock-free intensity cells. The audio thread reads only the column it needs.
- `core/Synth.*` performs additive synthesis. Each band has a phase-continuous sine oscillator. Gains ramp between columns and a smooth saturator bounds the mix. Silent bands skip waveform evaluation. The render callback takes arbitrary block lengths and uses no locks or heap allocations.
- `mac/Canvas.mm` implements the AppKit view. `mac/Audio.h` connects a 48 kHz mono source to AVAudioEngine for hardware output and sample-rate conversion. The standalone app has no third-party runtime dependencies.

## Plugin and Windows path

The CMake target `spectral` and its tests use C++17 without Apple headers. For a plugin, keep one Painting per instance, create Synth at the host rate during setup, and call render on the audio thread. The host adapter will need to handle channel layout, state saving, and transport or MIDI. Host positioning and tempo sync are still to be implemented. The standalone transport currently loops freely.

On Windows the core and tests are the available targets. A native Windows editor and audio adapter are future work. No plugin SDK is bundled.
