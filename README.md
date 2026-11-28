# GRM Open Labs

A live-coding relational physical modeling synthesizer and environment in VST3 and Standalone formats, powered by **GRML**, [cppgrm](https://github.com/innermost47/cppgrm), and [JUCE](https://juce.com).

Instead of writing rigid C++ classes and recompiling code for every physical iteration, **GRM Open Labs** brings the Global Relational Model directly inside the DAW: write physical equations, declare nodes, bind UI widgets, and compile your instrument in real time.

Free software under the AGPL-3.0.

---

## The GRM Family

- **[grm-core](https://github.com/innermost47/grm-core)**: The mathematical research behind the Global Relational Model.
- **[cppgrm](https://github.com/innermost47/cppgrm)**: The C++17 relational solver engine (single header, zero dependencies).
- **[pygrm](https://pypi.org/project/pygrm/)**: The Python implementation for experimentation, machine learning, and prototyping.
- **[GRM Guitar](https://github.com/innermost47/grm-guitar-vst)**: A physically modeled guitar whose lock-free split-thread architecture powers this testbench.

---

## Key Features

- **Live In-Plugin GRML Code Editor**:
  - Full syntax highlighting (keywords, nodes, relations, widgets, numbers, comments).
  - One-click / shortcut live compilation (`RELOAD / RUN`).
  - Error and status reporting banner directly in the header.
- **Dual & Split View Modes**:
  - `[CODE]` : Dedicated code editor for writing and testing GRML models.
  - `[CONTROLS]` : Clean, dynamically generated modular control rack containing knobs, sliders, toggles, and dropdowns.
  - `[SPLIT]` : Side-by-side view to tweak parameters while modifying code in real time.
- **Node-Driven Dynamic Widgets**:
  - UI controls are defined directly in GRML (`widget w_ten: labeled_slider(node=T, label=Tension, lo=20, hi=150)`).
  - Tweak a knob and watch the relational network re-solve and update audio characteristics instantly.
- **100% Agnostic Physical & DSP Engine**:
  - No hardcoded parameters: works with **any** node names (`speed`, `cut`, `res`, `s1`, `u_H0`, etc.).
  - Relations are solved by `cppgrm` (Gauss-Newton / Levenberg-Marquardt).
  - Evaluates continuous equations (`relate`), state variables (`var` and `set`), non-linear saturations (`rail`), and stereo audio outputs (`out`, `out_r`, or any `output`).
- **Lock-Free Multi-Thread Architecture**:
  - The real-time audio thread never runs constraint solvers, never allocates memory, and never takes locks.
  - Physical networks are solved on a dedicated background thread and posted via an SPSC lock-free `Mailbox`.
- **Integrated File Management**:
  - Open (`.grm`) and Export (`.grm`) script files directly from the plugin interface.
  - The active script is automatically serialized into your DAW session state.
- **Interactive Full-Width 88-Key Piano Keyboard**:
  - Responsive MIDI keyboard spanning A0 to C8, playable via mouse drag or external MIDI hardware.

---

## Architecture

GRM Open Labs strictly separates the relational physical solver from the real-time audio callback:

```text
       User Edits Code (.grm)           User Tweaks Knobs / Sliders
                  │                                   │
                  ▼                                   ▼
 ┌─── Message Thread (JUCE UI) ──────────────────────────────────────────────┐
 │  • Code Editor (GrmlTokeniser)                                            │
 │  • Dynamic Controls Rack (GrmlControlsView)                               │
 │  • GRML Parser & AST Compiler (GrmlEnvironment)                           │
 └───────────────────────────────────┬───────────────────────────────────────┘
                                     │ dirty flag / updated values
                                     ▼
 ┌─── Background Worker Thread (DynamicSolverThread) ────────────────────────┐
 │  • Solves physical constraint networks with cppgrm (grm::Network)         │
 │  • Resolves nonlinear equilibria, tensions, speeds, cutoff frequencies   │
 │  • Prepares DynamicGraphModel (relations, states, rails, outputs)         │
 └───────────────────────────────────┬───────────────────────────────────────┘
                                     │ Mailbox::post (Lock-Free pointer swap)
                                     ▼
 ┌─── Real-Time Audio Thread (AgnosticEngine::processBlock) ─────────────────┐
 │  • Mailbox::take (zero allocations, zero locks)                           │
 │  • Evaluates sample-rate assignments, state steps (set), and rails       │
 │  • Renders stereo output buffers (tanh protected)                         │
 └───────────────────────────────────────────────────────────────────────────┘
```

---

## GRML Script Example

Paste this into the plugin's code editor and click **RELOAD / RUN**:

```grm
# Inputs and parameters
input L = 0.65
input T = 70.0
input mu = 0.0068
input cut = 0.35
input res = 1.2
input gain = 0.8

# Physical relations solved by cppgrm
relate wave_speed: c^2 * mu / T = 1
relate fundamental: f1 * L / c = 0.5

# Discrete-time audio state variables (Non-linear ladder filter topology)
var s1 = 0
var s2 = 0
var s3 = 0
var s4 = 0

node in signed
node y1 signed
node y2 signed
node y3 signed
node y4 signed
node out signed
node out_r signed

# Filter loop relations
relate filter_in: in = 0.1 - res * s4
relate p1: y1 = s1 + cut * in - cut * s1
relate p2: y2 = s2 + cut * y1 - cut * s2
relate p3: y3 = s3 + cut * y2 - cut * s3
relate p4: y4 = s4 + cut * y3 - cut * s4

# Master outputs and saturations
rail y4 4.0
relate master_l: out = y4 * gain
relate master_r: out_r = y4 * gain

# State updates for the next sample tick
set s1 = y1
set s2 = y2
set s3 = y3
set s4 = y4

# UI Widget bindings (automatically placed in the CONTROLS rack)
widget w_len: labeled_slider(node=L, label=String Length (m), lo=0.2, hi=1.2)
widget w_ten: labeled_slider(node=T, label=String Tension (N), lo=20.0, hi=160.0)
widget w_cut: knob(node=cut, label=Filter Cutoff, lo=0.01, hi=0.99)
widget w_res: knob(node=res, label=Resonance, lo=0.0, hi=3.5)
widget w_vol: knob(node=gain, label=Master Volume, lo=0.0, hi=2.0)
```

---

## Project Structure

```text
grm-open-labs/
├── CMakeLists.txt                # Unified CMake build (JUCE 8 + cppgrm)
└── src/
    ├── PluginProcessor.h/cpp     # Audio processor, state persistence, MIDI
    ├── PluginEditor.h/cpp        # Toolbar, code editor, controls view switcher
    ├── grml/
    │   ├── GrmlEnvironment.hpp   # AST, ExprNode, Dijkstra's shunting-yard compiler
    │   ├── GrmlParser.hpp        # GRML language parser (nodes, relations, widgets)
    │   └── GrmlTokeniser.hpp     # JUCE syntax highlighter for GRML
    ├── engine/
    │   ├── AgnosticEngine.hpp    # Universal DSP graph executor (sample-by-sample)
    │   ├── DynamicSolverThread.hpp # Background solver thread calling cppgrm
    │   └── Mailbox.hpp           # SPSC lock-free pointer transfer mechanism
    └── ui/
        ├── GrmlControlsView.hpp  # Dynamic component generator (sliders, knobs, combos)
        └── Theme.hpp             # Dark vector LookAndFeel and color palette
```

---

## Build Instructions

### Prerequisites
- **CMake 3.22+**
- **Git**
- A **C++17** compatible compiler:
  - Windows: **Visual Studio 2022** (Desktop development with C++)
  - macOS: **Xcode 13+** / Clang
  - Linux: **GCC 9+** or **Clang 10+** (with ALSA, X11, and FreeType development headers)

CMake automatically fetches [cppgrm](https://github.com/innermost47/cppgrm) and [JUCE 8](https://github.com/juce-framework/JUCE).

### Windows (Visual Studio 2022)

```bat
git clone https://github.com/anthony-openlabs/grm-open-labs.git
cd grm-open-labs
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
```

### Linux & macOS

```sh
git clone https://github.com/anthony-openlabs/grm-open-labs.git
cd grm-open-labs
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

### Build Artifacts
- **VST3**: `build/GrmOpenLabs_artefacts/Release/VST3/GRM Open Labs.vst3`  
  (Copy to your DAW VST3 folder).
- **Standalone**: `build/GrmOpenLabs_artefacts/Release/Standalone/GRM Open Labs.exe` (or macOS app / Linux binary).  
  (Run directly for real-time live coding without needing a DAW host).

---

## License

This project is licensed under the **GNU Affero General Public License v3.0** (AGPL-3.0-or-later), matching the licensing of [cppgrm](https://github.com/innermost47/cppgrm) and [GRM Guitar](https://github.com/innermost47/grm-guitar-vst). See [LICENSE](LICENSE) for details.

JUCE is subject to its own licensing terms (GPLv3 or commercial license from Raw Material Software).