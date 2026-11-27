# GRM Open Labs

A plug-and-play VST3 and Standalone rapid-prototyping testbench for physical modeling synthesizers built on [cppgrm](https://github.com/innermost47/cppgrm) and [JUCE](https://juce.com).

Focus purely on the physics and DSP. Write plain C++17 in `models/` and `core/`, point CMake to your instrument folder, and build: **GRM Open Labs automatically generates all audio parameters, renders the UI controls (sliders, dropdowns, checkboxes), manages MIDI input, embeds an interactive virtual piano keyboard, and runs the real-time audio engine safely.**

Free software under the AGPL-3.0.

---

## The GRM Family

- **[grm-core](https://github.com/innermost47/grm-core)**: the Global Relational Model and the research behind it.
- **[cppgrm](https://github.com/innermost47/cppgrm)**: the relational solver engine, one single C++17 header with no dependencies.
- **[pygrm](https://pypi.org/project/pygrm/)**: the same engine as a Python package, handy for prototyping networks before writing C++.
- **[GRM Guitar](https://github.com/innermost47/grm-guitar-vst)**: a guitar built with GRM networks, whose split-thread architecture and developer documentation this testbench follows.
- **[GRM Hand Pan](https://github.com/innermost47/grm-hand-pan)**: a physically solved handpan (D Kurd) with its own touch sequencer.

---

## Why GRM Open Labs?

Building a physical modeling synthesizer plugin usually requires writing hundreds of lines of framework boilerplate: registering AudioProcessor parameters, creating UI sliders, wiring thread-safe FIFOs, and handling MIDI note queues.

**GRM Open Labs** removes that friction:

1. **Pure Physics**: Everything inside an instrument (`models/`, `core/`) is standard C++17 with zero host or JUCE dependencies.
2. **Automatic UI & Parameters**: Declare your physical parameters as a list of definitions; the harness dynamically generates the JUCE `AudioProcessorValueTreeState` (APVTS) and renders native sliders, dropdown lists (ComboBoxes), and toggle checkboxes automatically.
3. **Integrated Playable Piano**: An interactive, clickable MIDI keyboard is built into the bottom of the plugin window, allowing instant testing and preset tweaking with mouse or external MIDI.
4. **Thread-Safe by Design**: Relational network solving runs on a background worker thread (`SolverThread`). Solved data is transferred to the audio callback through a lock-free pointer mailbox (`Mailbox`). The audio thread never allocates, never locks, and never solves networks.
5. **Agnostic & Swappable**: Switch between instruments in CMake with a single argument (`-DINSTRUMENT_DIR=...`). Work on private or proprietary physical models in a git-ignored directory without modifying the harness.

---

## Architecture

The harness adheres strictly to the split-thread paradigm of [GRM Guitar](https://github.com/innermost47/grm-guitar-vst):

```text
  User Edits Sliders / Dropdowns
                │
                ▼
   ┌─── Message Thread ───────────────────────────────────────────────────┐
   │  APVTS / GenericAudioProcessorEditor + MidiKeyboardComponent        │
   └──────────────────────────────────┬───────────────────────────────────┘
                                      │ atomics / dirty flag
                                      ▼
   ┌─── Background Worker Thread (SolverThread) ──────────────────────────┐
   │  Calls solve_network(Settings, sampleRate, Model)                     │
   │  Solves cppgrm relational physics or precalculates modal parameters  │
   └──────────────────────────────────┬───────────────────────────────────┘
                                      │ Mailbox::post (lock-free)
                                      ▼
   ┌─── Real-Time Audio Thread (processBlock) ────────────────────────────┐
   │  Mailbox::take (lock-free pointer exchange)                          │
   │  Engine::updateModel(Model)                                          │
   │  Engine::noteOn / noteOff / render (modal oscillators, contact DSP)  │
   └──────────────────────────────────────────────────────────────────────┘
```

---

## Project Layout

```text
grm-open-labs/
├── CMakeLists.txt                # Builds JUCE & cppgrm, checks instrument contract
├── harness/                      # The fixed generic plugin engine (never changes)
│   ├── InstrumentContract.hpp    # Mutualized types: ParamDef, Settings, Mode
│   ├── Mailbox.hpp               # Lock-free SPSC pointer swap
│   ├── SolverThread.hpp          # Background parameter watcher & solver thread
│   ├── PluginProcessor.h/cpp     # APVTS generation, MIDI dispatch, audio block
│   └── PluginEditor.h            # Auto UI (sliders/combos) + on-screen piano
└── instruments/
    ├── example/           # Public reference instrument (modal physical synth)
    │   ├── models/
    │   │   ├── parameters.hpp    # Parameter definitions (ParamDef list)
    │   │   └── model.hpp         # Model struct computed by the solver
    │   └── core/
    │       ├── networks.hpp      # Physical equations / cppgrm solve_network
    │       └── engine.hpp        # Polyphonic DSP engine (Voice, Resonators)
    └── custom/                   # Git-ignored directory for your private WIP models
```

---

## The Instrument Contract

To plug any physical model into GRM Open Labs, provide an instrument directory containing **4 headers** under `models/` and `core/`:

### 1. `models/parameters.hpp`
Declares the parameters exposed to the DAW and interface using `grm::ParamDef`:

```cpp
#pragma once
#include "InstrumentContract.hpp"
#include <vector>

namespace poc {

inline const std::vector<grm::ParamDef>& get_model_parameters() {
    static const std::vector<grm::ParamDef> defs = {
        // Dropdown menu (juce::AudioParameterChoice)
        grm::ParamDef::Choice("geometry", "Geometry", { "String", "Bar", "Plate" }, 0),

        // Continuous slider (juce::AudioParameterFloat)
        grm::ParamDef::Float("tension", "Tension", 10.0f, 300.0f, 80.0f, "N"),

        // Toggle checkbox (juce::AudioParameterBool)
        grm::ParamDef::Bool("mute_room", "Mute Room", false)
    };
    return defs;
}

} // namespace poc
```

### 2. `models/model.hpp`
Defines the `Model` struct holding precomputed physical parameters (frequencies, decay rates, room coefficients).

### 3. `core/networks.hpp`
Implements the solve function executed by `SolverThread` whenever parameters change:

```cpp
#pragma once
#include "models/model.hpp"

namespace poc {

inline void solve_network(const grm::Settings& s, double sampleRate, Model& outModel) {
    float tension = s["tension"];
    // Solve relational networks or analytical physics...
}

} // namespace poc
```

### 4. `core/engine.hpp`
The real-time DSP engine implementing:
- `void prepare(double sampleRate, int samplesPerBlock)`
- `void updateModel(const Model& model)`
- `void noteOn(int midiNote, float velocity)`
- `void noteOff(int midiNote)`
- `void render(juce::AudioBuffer<float>& buffer)`

---

## Included Instrument Demo

The repository includes a complete physical modeling reference instrument (`instruments/example_string/`):
- **6 Geometries**: Stiff string, free-free bar, circular membrane (solved with analytical Bessel zeros), rectangular 2D plate, open air column, and closed air column (with viscothermal and radiation losses).
- **3 Exciters**: Hertzian nonlinear contact (implicit bisection solver), Bilbao bow friction model (implicit Newton-Raphson solver), and pluck release.
- **Sabine FDN Room**: 4-delay line Feedback Delay Network with air absorption filter and stabilized peak tracking.
- **8-Voice Polyphony** with voice stealing.

---

## Build Instructions

### Prerequisites
- **CMake 3.22+**
- **Git**
- A **C++17** compatible compiler:
  - Windows: **Visual Studio 2022** (Desktop development with C++)
  - macOS: **Xcode 13+** / Clang
  - Linux: **GCC 9+** or **Clang 10+** (with ALSA, X11, and FreeType development packages installed)

CMake automatically fetches [cppgrm](https://github.com/innermost47/cppgrm) and [JUCE](https://juce.com).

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

### Artifacts

- **VST3**: `build/GrmOpenLabs_artefacts/Release/VST3/GRM POC Harness.vst3`  
  (Copy to your system VST3 directory and rescan in your DAW).
- **Standalone**: `build/GrmOpenLabs_artefacts/Release/Standalone/GRM POC Harness.exe` (or executable on Linux/macOS).

---

## Compiling Your Own Instrument

To build a custom instrument without altering the template repository:

1. Create your instrument directory inside `instruments/custom/` (e.g. `instruments/custom/my_flute/`), or anywhere on your filesystem.
2. Ensure it contains `models/parameters.hpp`, `models/model.hpp`, `core/networks.hpp`, and `core/engine.hpp`.
3. Pass the path to CMake via `-DINSTRUMENT_DIR`:

```bash
cmake -B build -DINSTRUMENT_DIR="instruments/custom/my_flute"
cmake --build build --config Release
```

CMake checks that all 4 mandatory contract headers exist at configure time and configures MSVC / Clang paths automatically.

---

## License

This project is licensed under the **GNU Affero General Public License v3.0** (AGPL-3.0-or-later), matching the licensing of [cppgrm](https://github.com/innermost47/cppgrm) and [GRM Guitar](https://github.com/innermost47/grm-guitar-vst). See [LICENSE](LICENSE) for details.

JUCE is subject to its own licensing terms (GPLv3 or commercial license from Raw Material Software).