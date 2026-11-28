# GRM Open Labs

A live-coding relational physical modeling synthesizer and environment in VST3 and Standalone formats, powered by **GRML**, [cppgrm](https://github.com/innermost47/cppgrm), and [JUCE](https://juce.com).

Instead of writing rigid C++ classes and recompiling code for every physical iteration, **GRM Open Labs** brings the Global Relational Model directly inside the DAW: write physical equations, declare nodes, bind UI widgets, and compile your instrument in real time.

Free software under the AGPL-3.0.

<div align="center">
    <img src="docs/screenshot.png" alt="GRM Open Labs interface" width="800"/>
</div>

## The GRM Family

- **[grm-core](https://github.com/innermost47/grm-core)**: The mathematical research behind the Global Relational Model.
- **[cppgrm](https://github.com/innermost47/cppgrm)**: The C++17 relational solver engine (single header, zero dependencies).
- **[pygrm](https://pypi.org/project/pygrm/)**: The Python implementation for experimentation, machine learning, and prototyping.
- **[GRM Guitar](https://github.com/innermost47/grm-guitar-vst)**: A physically modeled guitar whose lock-free split-thread architecture powers this testbench.

---

## Key Features

- **Live In-Plugin GRML Code Editor**:
  - Full syntax highlighting (`GrmlTokeniser`) for keywords, widgets, identifiers, numbers, operators, strings, and comments.
  - Instant re-compilation (`Compile` / live reload) with clear error and status feedback in the top toolbar.
  - Line-wrapping helper (`wrapLongEditorLines`) for comfortable inspection of dense physical equations.

- **View Modes & Resizable Split Layout**:
  - `[CODE]`: Dedicated code editor and real-time node debugger view.
  - `[UI]`: Dynamically generated modular control rack (`GrmlControlsView`) using a `FlexBox` layout for knobs/toggles and a dedicated right-side scroll gutter so scrolling never triggers accidental parameter changes.
  - `[SPLIT]`: Side-by-side layout starting at a **50/50** balance with a `StretchableLayoutResizerBar` clamped away from 0% and 100% so neither pane can trap the other.

- **Real-Time Node Debugger (`NodeDebuggerComponent`)**:
  - Live telemetry readout of active nodes from the audio engine.
  - Color-coded values (green for positive, amber for negative, grey near zero, red for non-finite or extreme magnitudes).
  - One-click **RESET** (also triggered automatically when loading or resetting a GRML file) and **COPY ALL** with temporary **COPIED** confirmation feedback.

- **100% Agnostic Physical & DSP Engine (`AgnosticEngine`)**:
  - Works with arbitrary node names and physical networks without hardcoding instrument-specific parameters.
  - Background solver (`DynamicSolverThread`) runs `cppgrm` (`grm::Network`) on constraint relations and posts models to the audio thread via a lock-free `Mailbox`.
  - Real-time sample-by-sample evaluation (`process` / `render`) keeps MIDI inputs (`gate`, `velocity`, `pitch`, `freq`, `note`, `pitchbend`, `modwheel`) crisp and unsmoothed while smoothing parameter updates safely.

- **Physical Modeling, 3D Deformation & Acoustic Room Primitives (`GrmlDsp.hpp` & `RoomDSP.hpp`)**:
  - Generic, composable C++17 building blocks for modal frequencies and mode shapes (`geom_size`, `geom_freq`, `geom_shape`), mode activation (`mode_active`), modal integration (`modal_step`), Hertz contact (`hertz_force`), bow friction (`bow_friction`), edge detection and slewing (`rising_edge`, `slew`), 3D axis deformation (`axis_scale`, `deform_coord`, `deform_ratio`), DSP helpers (`sound_speed`, `db2lin`, `soft_clip`), and a 4-line Feedback Delay Network / Sabine stereo room model (`RoomDSP` / `RoomUnit`) callable via `room_l(...)` and `room_r()`.

- **Integrated File Management, Release Packaging & DAW State Persistence**:
  - Automatically copies `factory_synth.grml` into the `Release` VST3 and Standalone build artefacts so the factory patch is readily found at runtime.
  - Load and export `.grml` files directly from the toolbar (with protection against accidentally overwriting `factory_synth.grml`).
  - Serializes the active GRML source into DAW session state (`getStateInformation` / `setStateInformation`).

- **Interactive Full-Width 88-Key Piano Keyboard**:
  - MIDI keyboard spanning A0 to C8 (MIDI notes 21–108), playable via mouse or external MIDI devices.

---

## GRML Language & Keywords Reference

GRML is a declarative relational modeling language combining constraint declarations, discrete-time state transitions, mathematical expressions, safety rails, and UI widget bindings.

### 1. Node & Variable Declarations

| Keyword / Syntax               | Role                                                                                                                                 | Example               |
| ------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------ | --------------------- |
| `input <name> = <val>`         | Declares a controllable parameter or MIDI/UI input node with an initial value.                                                       | `input pitch = 220.0` |
| `var <name> = <val>`           | Declares a state variable updated across audio sample steps via `set`.                                                               | `var q1 = 0.0`        |
| `node <name> [signed] [fixed]` | Declares an intermediate or relational node (`signed` allows signed values; `fixed` marks fixed/constrained behavior in the solver). | `node f1 signed`      |
| `output <name>`                | Declares an output node (stereo outputs default to `out` and `out_r`).                                                               | `output out`          |
| `observe <name> = <val>`       | Provides an observation / measurement target for the relational solver.                                                              | `observe f1 = 220.0`  |

### 2. Equations, State Updates & Rails

| Keyword / Syntax                                  | Role                                                                                                                                                | Example                    |
| ------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------- |
| `relate <id>: <target> = <expr>` *(alias: `rel`)* | Defines a relational equation or expression evaluated in the graph.                                                                                 | `relate f1_eq: f1 = pitch` |
| `set <var> = <expr>`                              | Updates a state variable (`var`) at the end of the sample step using `nextStatesBuffer` so updates happen cleanly without read-after-write hazards. | `set q1 = nq1`             |
| `rail <node> <limit>`                             | Clamps a node's magnitude to `[-limit, +limit]` to prevent runaway values or blow-ups.                                                              | `rail nq1 0.5`             |

### 3. Modular Templates (`network` / `call`)

| Keyword / Syntax                                             | Role                                                                     | Example                             |
| ------------------------------------------------------------ | ------------------------------------------------------------------------ | ----------------------------------- |
| `network <name>(<p1>, <p2>, ...)` ... `end` *(alias: `net`)* | Defines a reusable sub-network template with `{param}` placeholders.     | `network resonator(f, d)` ... `end` |
| `call <name>(<p1>=<v1>, ...)` *(alias: `cl`)*                | Instantiates a declared `network` template with parameter substitutions. | `call resonator(f=220.0, d=0.999)`  |

### 4. Built-In Expression Functions & Operators

`ExpressionCompiler` supports arithmetic operators (`+`, `-`, unary `-`, `*`, `/`, `^`), parentheses `(...)`, and built-in functions:

- **Trigonometric & Math**: `sin(x)`, `cos(x)`, `exp(x)` (clamped to `[-50, 50]`), `sqrt(x)`, `tanh(x)`, `abs(x)`.
- **Signal Conditioning & Control (`GrmlDsp.hpp`)**:
  - `rising_edge(current, previous)` — Returns the positive rising edge `max(current - previous, 0)` (strictly `0` on release/falling edges).
  - `slew(current, target, rate_hz, dt)` — Exponential first-order slew limiter at rate `rate_hz` over step `dt`.
  - `mode_active(mode_index, active_modes_count)` — Returns the active weight (`0.0` to `1.0`) for mode `mode_index` given `active_modes_count`.
- **Geometry, Modes & Excitation (`GrmlDsp.hpp`)**:
  - `geom_size(kind, f0, a_param, b_param, c_param)` — Solves primary physical dimension for mode 1 at `f0` across geometry kinds (`0` = string, `1` = bar, `2` = membrane, `3` = plate, `4` = open tube, `5` = closed tube).
  - `geom_freq(kind, f0, mode_idx, p1, p2)` — Computes mode frequency for mode index `mode_idx` and geometry `kind`.
  - `geom_shape(kind, mode_idx, x_pos, p1)` — Evaluates spatial mode shape at normalized coordinate `x_pos`.
  - `modal_step(x, x_prev, force, freq_hz, decay_rate, mass_kg, dt)` — Advances a damped modal oscillator by one sample.
  - `hertz_force(hammer_pos, hammer_vel, surface_pos, compliance_g, hammer_mass, stiffness_k, exponent_p, dt)` — Solves implicit Hertz contact force `F = K * d^p`.
  - `bow_friction(bow_speed, relative_vel, normal_force, mu_peak, sharpness)` — Evaluates stick-slip bow friction force.
- **3D Axis Deformation (`GrmlDsp.hpp`)**:
  - `axis_scale(axis_code, sx, sy, sz)` — Selects scale factor for axis `0` (X), `1` (Y), or `2` (Z).
  - `deform_coord(coord, secondary_coord, axis_code, stretch, warp)` — Warps/stretches a normalized spatial coordinate along an axis (`X`, `Y`, `Z`).
  - `deform_ratio(base_ratio, mode_idx, axis_code, stretch, twist, bend)` — Applies axis-aware stretching, twist, and bending dispersion to modal ratios.
- **Acoustic & DSP Helpers (`GrmlDsp.hpp` & `RoomDSP.hpp`)**:
  - `db2lin(db)` — Converts decibels to linear gain (`10^(db / 20)`).
  - `sound_speed(celsius)` — Computes speed of sound in air (`m/s`) from temperature in `°C`.
  - `soft_clip(x)` — Safe `tanh` saturation guarding against non-finite values.
  - `room_l(signal, room_size, absorption, distance, temperature)` — Steps the stereo `RoomDSP` model for the current sample and returns the left channel output.
  - `room_r()` — Returns the right channel output computed by the most recent `room_l(...)` step.

### 5. UI Widget Bindings (`widget`)

Syntax:

```grml
widget <id>: <widget_type>(node=<target_node>, label="<Text>", lo=<min>, hi=<max>, def=<default>)

```

Supported widget types in `GrmlParser` and `GrmlControlsView`:

* `labeled_slider` / `slider` -> Horizontal linear slider with numeric readout (`WidgetType::Slider`).
* `knob` / `knobs4` -> Rotary knob arranged in a wrapping `FlexBox` grid (`WidgetType::Knob`).
* `on_off` / `toggle` -> Boolean toggle button (`WidgetType::Toggle`).
* `mode` / `choice` -> Dropdown `ComboBox` (`options=Label A=0|Label B=1|...`, `WidgetType::Choice`).

---

## Architecture

GRM Open Labs separates UI compilation, background constraint solving, and real-time audio rendering so the audio thread stays deterministic and lock-free:

```text
       User Edits Code (.grml)         User Tweaks Knobs / Sliders / MIDI
                  │                                   │
                  ▼                                   ▼
 ┌─── Message Thread (JUCE UI) ──────────────────────────────────────────────┐
 │  • Code Editor (GrmlTokeniser) & Resizable Split (StretchableLayout)     │
 │  • FlexBox Controls Rack (GrmlControlsView) & RT Debugger               │
 │  • GRML Parser & AST Compiler (GrmlParser / GrmlEnvironment)              │
 └───────────────────────────────────┬───────────────────────────────────────┘
                                     │ updateProgram / updateNodeValue
                                     ▼
 ┌─── Background Worker Thread (DynamicSolverThread) ────────────────────────┐
 │  • Builds grm::Network and solves constraints with cppgrm                 │
 │  • Produces DynamicGraphModel (constants, states, relations, rails)       │
 └───────────────────────────────────┬───────────────────────────────────────┘
                                     │ Mailbox::post (Lock-Free pointer swap)
                                     ▼
 ┌─── Real-Time Audio Thread (AgnosticEngine::processBlock) ─────────────────┐
 │  • Mailbox::take + MIDI event splitting (Note On / Note Off / CC / PB)    │
 │  • Evaluates relations, DSP helpers (GrmlDsp / RoomDSP), rails & set      │
 │  • Renders protected stereo audio & publishes telemetry snapshot           │
 └───────────────────────────────────────────────────────────────────────────┘

```

---

## GRML Script Example

Paste this into the plugin's code editor and compile to test modal synthesis, mode gating, 3D axis deformation, rising-edge note gating, and `RoomDSP` stereo output:

```grml
# Inputs and physical parameters
input pitch = 220.0
input gate = 0.0
input velocity = 0.8
input geometry = 0.0
input modes = 2.0
input deform_axis = 2.0
input scale_z = 1.0
input deform_warp = 0.0
input position = 0.13
input pickup = 0.80
input loss = 1.0e-4
input air_damp = 1.0
input damper = 30.0
input temperature = 20.0
input distance = 2.0
input room = 8.0
input absorption = 0.2
input level = 0.0

# Discrete time step (48 kHz) and state variables
var prev_gate = 0.0
var gate_sm = 0.0
var q1 = 0.0
var q1_prev = 0.0
var q2 = 0.0
var q2_prev = 0.0
var y_p_prev = 0.0

node dt_c signed
node pi_c signed
node pos_def signed
node pick_def signed
node trig_pos signed
node next_gate_sm signed
node act1 signed
node act2 signed
node f1 signed
node f2 signed
node e1 signed
node e2 signed
node p1 signed
node p2 signed
node nq1 signed
node nq2 signed
node y_p_cur signed
node v_rad signed
node lvl_lin signed
output out
output out_r

relate dt_def: dt_c = 0.00002083333
relate pi_def: pi_c = 3.14159265

# Rising-edge-only trigger (0 on Note Off) and slewed gate for release damping
relate trig_eq: trig_pos = rising_edge(gate, prev_gate)
relate gsm_eq: next_gate_sm = slew(gate_sm, gate, 240.0, dt_c)

# Active mode weights and axis-deformed coordinates/frequencies
relate act1_eq: act1 = mode_active(1.0, modes)
relate act2_eq: act2 = mode_active(2.0, modes)
relate posd_eq: pos_def = deform_coord(position, pickup, deform_axis, scale_z, deform_warp)
relate pickd_eq: pick_def = deform_coord(pickup, position, deform_axis, scale_z, deform_warp)

relate f1_eq: f1 = deform_ratio(geom_freq(geometry, pitch, 1.0, 0.001, 1.3), 1.0, deform_axis, scale_z, deform_warp, scale_z - 1.0)
relate f2_eq: f2 = deform_ratio(geom_freq(geometry, pitch, 2.0, 0.001, 1.3), 2.0, deform_axis, scale_z, deform_warp, scale_z - 1.0)

relate e1_eq: e1 = geom_shape(geometry, 1.0, pos_def, deform_warp)
relate e2_eq: e2 = geom_shape(geometry, 2.0, pos_def, deform_warp)
relate p1_eq: p1 = geom_shape(geometry, 1.0, pick_def, deform_warp + 1.0)
relate p2_eq: p2 = geom_shape(geometry, 2.0, pick_def, deform_warp + 1.0)

# Modal step, radiated velocity, and stereo RoomDSP output
relate nq1_eq: nq1 = modal_step(q1, q1_prev, trig_pos * velocity * 120.0 * e1 * act1, f1, pi_c * f1 * loss + air_damp + (1.0 - next_gate_sm) * damper, 0.01, dt_c)
relate nq2_eq: nq2 = modal_step(q2, q2_prev, trig_pos * velocity * 120.0 * e2 * act2, f2, pi_c * f2 * loss + air_damp + (1.0 - next_gate_sm) * damper * 1.2, 0.01, dt_c)
rail nq1 0.5
rail nq2 0.5

relate yp_eq: y_p_cur = p1 * nq1 * act1 + p2 * nq2 * act2
relate vrad_eq: v_rad = ((y_p_cur - y_p_prev) / dt_c) * 0.01
rail v_rad 0.7

relate lvl_eq: lvl_lin = db2lin(level)
relate outl_eq: out = soft_clip(room_l(v_rad, room, absorption, distance, temperature) * lvl_lin)
relate outr_eq: out_r = soft_clip(room_r() * lvl_lin)

set prev_gate = gate
set gate_sm = next_gate_sm
set q1_prev = q1
set q1 = nq1
set q2_prev = q2
set q2 = nq2
set y_p_prev = y_p_cur

# UI Widget bindings
widget w_pitch: labeled_slider(node=pitch, label="Pitch (Hz)", lo=55.0, hi=880.0, def=220.0)
widget w_modes: labeled_slider(node=modes, label="Modes", lo=1.0, hi=2.0, def=2.0)
widget w_sz:    knob(node=scale_z, label="Scale Z", lo=0.2, hi=4.0, def=1.0)
widget w_warp:  knob(node=deform_warp, label="Warp / Twist", lo=-2.0, hi=2.0, def=0.0)
widget w_dmp:   knob(node=damper, label="Damper (1/s)", lo=0.0, hi=200.0, def=30.0)
widget w_room:  labeled_slider(node=room, label="Room size (m)", lo=2.0, hi=60.0, def=8.0)
widget w_abs:   knob(node=absorption, label="Absorption", lo=0.01, hi=1.0, def=0.2)
widget w_dist:  labeled_slider(node=distance, label="Distance (m)", lo=0.3, hi=30.0, def=2.0)
widget w_lvl:   knob(node=level, label="Level (dB)", lo=-40.0, hi=20.0, def=0.0)

```

---

## Project Structure

```text
grm-open-labs/
├── CMakeLists.txt                  # Unified CMake build (JUCE 8 + cppgrm + Release copy)
└── src/
    ├── PluginProcessor.h/cpp       # Audio processor, MIDI routing, DAW state persistence
    ├── PluginEditor.h/cpp          # Toolbar, view modes, resizable split layout, code editor
    ├── grml/
    │   ├── GrmlDsp.hpp             # Generic DSP, modal, contact, and 3D deformation functions
    │   ├── GrmlEnvironment.hpp     # AST, ExprNode, expression compiler
    │   ├── GrmlParser.hpp          # GRML parser (nodes, relations, networks, widgets)
    │   └── GrmlTokeniser.hpp       # JUCE syntax highlighter for GRML
    ├── engine/
    │   ├── AgnosticEngine.hpp      # Universal sample-by-sample graph executor
    │   ├── DynamicSolverThread.hpp # Background solver thread calling cppgrm
    │   ├── Mailbox.hpp             # SPSC lock-free pointer transfer mechanism
    │   └── RoomDSP.hpp             # 4-line FDN & Sabine acoustic room processor
    └── ui/
        ├── GrmlControlsView.hpp    # FlexBox control rack with scroll gutter
        ├── NodeDebuggerComponent.h   # Live node telemetry with color coding, reset & copy
        └── Theme.hpp               # Dark vector LookAndFeel and color palette

```

---

## Build Instructions

### Prerequisites

* **CMake 3.22+**
* **Git**
* A **C++17** compatible compiler:
* Windows: **Visual Studio 2022** or **MSVC Build Tools** + Ninja
* macOS: **Xcode 13+** / Clang
* Linux: **GCC 9+** or **Clang 10+** (with ALSA, X11, and FreeType development headers)



CMake automatically fetches [cppgrm](https://github.com/innermost47/cppgrm) and [JUCE 8](https://github.com/juce-framework/JUCE).

### Windows (Visual Studio 2022)

```bat
git clone [https://github.com/innermost47/grm-open-labs.git](https://github.com/innermost47/grm-open-labs.git)
cd grm-open-labs
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release

```

### Linux & macOS

```sh
git clone [https://github.com/innermost47/grm-open-labs.git](https://github.com/innermost47/grm-open-labs.git)
cd grm-open-labs
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

```

### Build Artifacts

* **VST3**: `build/GrmOpenLabs_artefacts/Release/VST3/GRM Open Labs.vst3` (with `factory_synth.grml` copied on Release builds; copy to your DAW VST3 folder).
* **Standalone**: `build/GrmOpenLabs_artefacts/Release/Standalone/GRM Open Labs.exe` (or macOS app / Linux binary, with `factory_synth.grml` copied alongside it).

---

## License

This project is licensed under the **GNU Affero General Public License v3.0** (AGPL-3.0-or-later), matching the licensing of [cppgrm](https://github.com/innermost47/cppgrm) and [GRM Guitar](https://github.com/innermost47/grm-guitar-vst). See `LICENSE` for details.

JUCE is subject to its own licensing terms (GPLv3 or commercial license from Raw Material Software).