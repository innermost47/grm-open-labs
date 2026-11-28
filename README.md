# GRM Open Labs

A live-coding relational physical modeling synthesizer and environment in VST3 and Standalone formats, powered by **GRML**, [cppgrm](https://github.com/innermost47/cppgrm), and [JUCE](https://juce.com).

Instead of writing rigid C++ classes and recompiling code for every physical iteration, **GRM Open Labs** brings the Global Relational Model directly inside the DAW: write physical equations, declare nodes, bind UI widgets, and compile your instrument in real time.

Free software under the AGPL-3.0.

<div align="center">
    <img src="docs/screenshot.png" alt="GRM Open Labs interface" width="800"/>
</div>

## The GRM Family

* **[grm-core](https://github.com/innermost47/grm-core)**: The mathematical research behind the Global Relational Model.
* **[cppgrm](https://github.com/innermost47/cppgrm)**: The C++17 relational solver engine (single header, zero dependencies).
* **[pygrm](https://pypi.org/project/pygrm/)**: The Python implementation for experimentation, machine learning, and prototyping.
* **[GRM Guitar](https://github.com/innermost47/grm-guitar-vst)**: A physically modeled guitar whose lock-free split-thread architecture powers this testbench.

---

## Key Features

* **Live In-Plugin GRML Code Editor**:
* Full syntax highlighting (`GrmlTokeniser`) for keywords, widgets, identifiers, numbers, operators, strings, and comments.
* Instant re-compilation (`Compile` / live reload) with clear error and status feedback in the top toolbar.
* Line-wrapping helper (`wrapLongEditorLines`) for comfortable inspection of dense physical equations.


* **View Modes & Resizable Split Layout**:
* `[CODE]` : Dedicated code editor and real-time node debugger view.
* `[UI]` : Dynamically generated modular control rack (`GrmlControlsView`) using a `FlexBox` layout for knobs/toggles and a dedicated right-side scroll gutter so scrolling never triggers accidental parameter changes.
* `[SPLIT]` : Side-by-side layout starting at a **50/50** balance with a `StretchableLayoutResizerBar` clamped away from 0% and 100% so neither pane can trap the other.


* **Real-Time Node Debugger (`NodeDebuggerComponent`)**:
* Live telemetry readout of active nodes from the audio engine.
* Color-coded values (green for positive, amber for negative, grey near zero, red for non-finite or extreme magnitudes).
* One-click **RESET** (also triggered automatically when loading or resetting a GRML file) and **COPY ALL** with temporary **COPIED** confirmation feedback.


* **100% Agnostic Physical & DSP Engine (`AgnosticEngine`)**:
* Works with arbitrary node names and physical networks without hardcoding instrument-specific parameters.
* Background solver (`DynamicSolverThread`) runs `cppgrm` (`grm::Network`) on constraint relations and posts models to the audio thread via a lock-free `Mailbox`.
* Real-time sample-by-sample evaluation (`process` / `render`) keeps MIDI inputs (`gate`, `velocity`, `pitch`, `freq`, `note`, `pitchbend`, `modwheel`) crisp and unsmoothed while smoothing parameter updates safely.


* **Acoustic Room & DSP Primitives (`GrmlDsp.hpp` & `RoomDSP.hpp`)**:
* Decoupled DSP utilities (`soundSpeed`, `dbToLinear`, `softClip`, `modalStep`, `hertzForce`, `bowFriction`) and a 4-line Feedback Delay Network / Sabine room model (`RoomDSP` / `RoomUnit`) callable directly from GRML expressions via `room_l(...)` and `room_r()`.


* **Integrated File Management & DAW State Persistence**:
* Load and export `.grml` files directly from the toolbar (with protection against accidentally overwriting `factory_synth.grml`).
* Serializes the active GRML source into DAW session state (`getStateInformation` / `setStateInformation`).


* **Interactive Full-Width 88-Key Piano Keyboard**:
* MIDI keyboard spanning A0 to C8 (MIDI notes 21–108), playable via mouse or external MIDI devices.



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

| Keyword / Syntax                     | Role | Example |
| ------------------------------------ | ---- | ------- |
| `relate <id>: <target> = <expr>`<br> |

<br>*(alias: `rel`)* | Defines a relational equation or expression evaluated in the graph. | `relate f1_eq: f1 = pitch` |
| `set <var> = <expr>` | Updates a state variable (`var`) at the end of the sample step using `nextStatesBuffer` so updates happen cleanly without read-after-write hazards. | `set q1 = nq1` |
| `rail <node> <limit>` | Clamps a node's magnitude to `[-limit, +limit]` to prevent runaway values or blow-ups. | `rail nq1 0.5` |

### 3. Modular Templates (`network` / `call`)

| Keyword / Syntax                                | Role | Example |
| ----------------------------------------------- | ---- | ------- |
| `network <name>(<p1>, <p2>, ...)` ... `end`<br> |

<br>*(alias: `net`)* | Defines a reusable sub-network template with `{param}` placeholders. | `network resonator(f, d)` ... `end` |
| `call <name>(<p1>=<v1>, ...)`<br>

<br>*(alias: `cl`)* | Instantiates a declared `network` template with parameter substitutions. | `call resonator(f=220.0, d=0.999)` |

### 4. Built-In Expression Functions & Operators

`ExpressionCompiler` supports arithmetic operators (`+`, `-`, unary `-`, `*`, `/`, `^`), parentheses `(...)`, and built-in functions:

* **Trigonometric & Math**: `sin(x)`, `cos(x)`, `exp(x)` (clamped to `[-50, 50]`), `sqrt(x)`, `tanh(x)`, `abs(x)`.
* **Acoustic & DSP Helpers (`GrmlDsp.hpp`)**:
* `db2lin(db)` — Converts decibels to linear gain (`10^(db / 20)`).
* `sound_speed(celsius)` — Computes speed of sound in air (`m/s`) from temperature in `°C`.
* `soft_clip(x)` — Safe `tanh` saturation guarding against non-finite values.
* `room_l(signal, room_size, absorption, distance, temperature)` — Steps the stereo `RoomDSP` model for the current sample and returns the left channel output.
* `room_r()` — Returns the right channel output computed by the most recent `room_l(...)` step.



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

Paste this into the plugin's code editor and compile to test modal synthesis, exponential damping, rising-edge note gating, and `RoomDSP` stereo output:

```grml
# Inputs and physical parameters
input pitch = 220.0
input gate = 0.0
input velocity = 0.8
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

node dt_c signed
node pi_c signed
node gate_rise signed
node trig_pos signed
node next_gate_sm signed
node sigma1 signed
node r1 signed
node a1_1 signed
node nq1 signed
node lvl_lin signed
output out
output out_r

relate dt_def: dt_c = 0.00002083333
relate pi_def: pi_c = 3.14159265

# Rising-edge-only trigger (0 on Note Off) and smoothed gate for release damping
relate gdiff_eq: gate_rise = gate - prev_gate
relate trig_eq: trig_pos = 0.5 * (abs(gate_rise) + gate_rise)
relate gsm_eq: next_gate_sm = gate_sm * 0.995 + gate * 0.005

# Exponential damping r = exp(-sigma * dt) driven by loss, air_damp, and damper
relate sig_eq: sigma1 = pi_c * pitch * loss + air_damp + (1.0 - next_gate_sm) * damper
relate r1_eq: r1 = exp(-sigma1 * dt_c)
relate a1_eq: a1_1 = 2.0 * r1 * cos(2.0 * pi_c * pitch * dt_c)

# Modal step and output through stereo RoomDSP
relate nq1_eq: nq1 = a1_1 * q1 - (r1 * r1) * q1_prev + (dt_c * dt_c / 0.01) * trig_pos * velocity * 120.0
rail nq1 0.5

relate lvl_eq: lvl_lin = db2lin(level)
relate outl_eq: out = soft_clip(room_l(nq1 * 80.0, room, absorption, distance, temperature) * lvl_lin)
relate outr_eq: out_r = soft_clip(room_r() * lvl_lin)

set prev_gate = gate
set gate_sm = next_gate_sm
set q1_prev = q1
set q1 = nq1

# UI Widget bindings
widget w_pitch: labeled_slider(node=pitch, label="Pitch (Hz)", lo=55.0, hi=880.0, def=220.0)
widget w_loss:  knob(node=loss, label="Loss factor", lo=1.0e-5, hi=0.1, def=1.0e-4)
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
├── CMakeLists.txt                  # Unified CMake build (JUCE 8 + cppgrm)
└── src/
    ├── PluginProcessor.h/cpp       # Audio processor, MIDI routing, DAW state persistence
    ├── PluginEditor.h/cpp          # Toolbar, view modes, resizable split layout, code editor
    ├── grml/
    │   ├── GrmlDsp.hpp             # Generic DSP functions & RoomUnit wrapper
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
git clone https://github.com/innermost47/grm-open-labs.git
cd grm-open-labs
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release

```

### Linux & macOS

```sh
git clone https://github.com/innermost47/grm-open-labs.git
cd grm-open-labs
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

```

### Build Artifacts

* **VST3**: `build/GrmOpenLabs_artefacts/Release/VST3/GRM Open Labs.vst3`
(Copy to your DAW VST3 folder).
* **Standalone**: `build/GrmOpenLabs_artefacts/Release/Standalone/GRM Open Labs.exe` (or macOS app / Linux binary).
(Run directly for real-time live coding without needing a DAW host).

---

## License

This project is licensed under the **GNU Affero General Public License v3.0** (AGPL-3.0-or-later), matching the licensing of [cppgrm](https://github.com/innermost47/cppgrm) and [GRM Guitar](https://github.com/innermost47/grm-guitar-vst). See [LICENSE](https://www.google.com/search?q=LICENSE) for details.

JUCE is subject to its own licensing terms (GPLv3 or commercial license from Raw Material Software).