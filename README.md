# Combwarp

A VST3 **effect** that combines a comb filter, a phaser, a disperser and a frequency
shifter, with a Serum-style FX rack, four drawable LFOs, four macros and a high-resolution
spectrogram.

![Main page](docs/main.png)

## The idea in one line

The input is turned into an analytic (complex) signal, shifted down by **Stretch**, run
through 1-4 **stacked** stages, then shifted back up. Each stage adds a delayed dry leg
to an allpass-chain wet leg (the **disperser**). The wet leg's phase is rotated by a
running angle (**Rate**). That rotation is a through-zero frequency shift, so the notches
slide forever in one direction (barber-pole) rather than bouncing back. Because the
whole chain runs on a shifted spectrum, Stretch moves the harmonic notch series by a
fixed number of Hz, which makes it **inharmonic**. Everything happens sample by sample,
so the plugin adds **no latency**.

## MAIN page

| Control | What it does |
|---|---|
| **Spectrogram** | Scrolling log-frequency waterfall (newest on top), with 8192- and 4096-point FFTs blended across the range, drawn at your screen's real pixel density. The white line is the Stretch frequency. Hover over it to read the frequency. Colours and speed are in the gear menu. |
| **Stretch** | Shifts the notch pattern by ±5 kHz (inharmonic comb). Drag the value. |
| **Stack** | Runs the comb x1-x4 in series for deeper, sharper notches. |
| **Wet Gain / Mix** | Wet level and dry/wet blend. |
| **Rate** | Phaser speed in Hz (negative sweeps downwards). The clock icon switches to **tempo sync** (signed divisions, locked to the song position). The pill turns on **retrigger**, which resets the sweep on play or on a MIDI note. |
| **Phase** | Static rotation / phase offset of the sweep. |
| **Delay** | Offsets the dry and wet legs in time (±10 ms). Turn right to delay the dry leg, left to delay the wet leg. This creates the dense comb lines. |
| **Width** (XY pad) | The disperser. **Left/right = frequency** (where the notches sit). **Up/down = pinch**: low spreads the notches out across the spectrum, high bunches every stage onto one frequency for the disperser "zap". The **x8 box = amount** (number of notches, 0-32). Drag it or scroll it. It moves in whole numbers, or hold **Shift** for fractional values: the last stage fades in smoothly. |
| **Feedback** tab | Amount, delay time (0.05-100 ms), polarity +/-, and an XY pad for the loop's tone (centre / width). |
| **Utility** | A phase-preserving **clipper** (drive / ceiling) in the loop that keeps feedback safe, plus a **DC filter**. |

## FX page

Four modules, each with its own on/off. Drag a module's dotted grip to **reorder** the chain.

- **Distort**: Soft Clip, Hard Clip, Tube, Diode, Fold, Sine Fold, Rectify, Bitcrush, Downsample. Controls: Drive, Out, Mix. A live curve display.
- **Filter**: L/B/H 12 and 24 (morphing), Ladder, Comb +/-, Formant (vowel), Scream. Controls: Cutoff, Res, Drive, Morph, Mix. A live response display.
- **OTT**: 3-band upward/downward compressor. Controls: Drive, Up, Down, Time, Stack (x1-x3), Mix. Shows band meters.
- **EQ**: Two bands (Hi / Lo), each Cut / Shelf / Peak / Notch. Drag the points in the display.

## Modulation

- **LFO 1-4**: Draw your own shape. Drag points; drag the small dots between points to bend
  a segment; double-click to add or remove a point; hold Shift to snap; right-click for preset shapes.
  Each LFO has Hz or tempo sync, retrigger, Offset (phase) and Smooth.
- **Macros 1-4**: Double-click a name to rename it.
- **Assigning**: drag the small dial under an LFO tab or a macro onto almost any knob, slider,
  readout or the Width pad. A ring shows the depth. Drag the outer ring (or alt-drag) to change
  it. Right-click a control to invert or remove a modulation.

## Presets

Factory presets are built in. Use **< >** to step through them and the **dice** for a random one.
Click the name for the list, and use **⋮** to save your own (stored in your user app-data
folder under `Combwarp/Presets`). Your project saves the full state, including LFO shapes,
modulation, macro names and FX order.

## Building

- **Windows, one click:** run `build_windows.bat` (it needs Visual Studio with "Desktop development with C++").
- **Any OS:** `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release --target Combwarp_VST3`
- **Tests:** add `-DCOMBWARP_BUILD_TESTS=ON`, then run `CombwarpEngineTest` (DSP and state checks). On Linux, run
  `CombwarpLifecycleTest` and `CombwarpScreenshot <dir>` under Xvfb.
- GitHub Actions builds a ready-to-install `Combwarp.vst3` for Windows on every push (Actions tab → artifact).

JUCE 8 is fetched automatically, or you can point `-DCOMBWARP_JUCE_PATH=` at an existing checkout.
