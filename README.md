# GRM Open Labs

A plug-and-play VST3 and Standalone modular physical modeling testbench built on [cppgrm](https://github.com/innermost47/cppgrm) and [JUCE](https://juce.com).

Focus purely on the physics and DSP. Write plain C++17 in `models/` and `core/`, point CMake to your instrument folder, and build: **GRM Open Labs automatically generates all audio parameters, arranges controls into a wide multi-column modular rack, embeds an interactive full-width 88-key piano keyboard, supports custom color theming, and runs the real-time audio engine safely without locks or allocations.**

Free software under the AGPL-3.0.

## Video demo

[![Watch the GRM Open Labs demo on YouTube](https://img.youtube.com/vi/HEzpGXRavG8/maxresdefault.jpg)](https://www.youtube.com/watch?v=HEzpGXRavG8)  


## The GRM Family

- **[grm-core](https://github.com/innermost47/grm-core)**: the Global Relational Model and the research behind it.
- **[cppgrm](https://github.com/innermost47/cppgrm)**: the relational solver engine, one single C++17 header with no dependencies.
- **[pygrm](https://pypi.org/project/pygrm/)**: the same engine as a Python package, ideal for prototyping physical networks before writing C++.
- **[GRM Guitar](https://github.com/innermost47/grm-guitar-vst)**: a physically modeled guitar whose split-thread architecture and developer documentation this testbench follows.
- **[GRM Hand Pan](https://github.com/innermost47/grm-hand-pan)**: a physically solved handpan (D Kurd) with its own touch sequencer.

---

## Features

- **4-Module Acoustic Assembly**: Connect up to four independent physical vibrating bodies (*Strings, Bars, Membranes, Thin Discs, Plates, Acoustic Tubes*) via an impedance transfer matrix.
- **3D Shape Profiling (`shape_z`)**: Continuous morphological transformation—turn a flat plate into a dome/bowl/bell (shallow spherical shell theory), flare a cylindrical tube into a cone/horn, or carve an arch into a bar.
- **Multi-Column Modular Rack UI**: Automatically arranges parameters into 6 dedicated visual columns (`EXCITER`, `MODULE 1` to `MODULE 4`, and `COUPLING & ROOM`) inside a clean 1380×780 window.
- **Full-Width 88-Key Piano**: Built-in responsive MIDI keyboard spanning the entire width (A0 to C8), playable with mouse drag or external MIDI hardware.
- **Customizable Theming System**: Drop an optional `custom_theme.hpp` into any instrument folder to instantly reskin the plugin with your own color palette and sleek minimalist vector rotary knobs.
- **Shared Room & Space Acoustics (`RoomDSP.hpp`)**: A fully operational, crack-free Sabine 4-line Feedback Delay Network (FDN) room reverberation module built into the harness core. Easily shared and configured by any custom instrument to place physical models inside realistic virtual spaces.
- **100% Framework Agnosticism**: The JUCE layer (`harness/`) remains completely generic. Instruments are swapped via a single CMake argument (`-DINSTRUMENT_DIR=...`).

---

## The Included Example: 4-Body Modular Physical Synthesizer

The default instrument included in `instruments/example/` is a modular acoustic laboratory capable of producing realistic guitars, percussion, cymbals, bells, and chimera instruments through physical coupling alone:

```text
       EXCITER (Strike / Pluck / Bow)
                      │
                      ▼
               ┌──────────────┐
               │   MODULE 1   │ (e.g. 1D String, 2D Skin, etc.)
               └──────┬───────┘
                      │
                      ▼  ◄── Coupling 1->2 (Bridge / Contact transfer)
               ┌──────────────┐
               │   MODULE 2   │ (e.g. 2D Soundboard, Drum Shell...)
               └──────┬───────┘
                      │
                      ▼  ◄── Coupling 2->3 & Direct 1->3
               ┌──────────────┐
               │   MODULE 3   │ (e.g. Acoustic Tube / Cavity)
               └──────┬───────┘
                      │
                      ▼  ◄── Coupling 3->4
               ┌──────────────┐
               │   MODULE 4   │ (e.g. Resonating Cymbal / Bell)
               └──────┬───────┘
                      │
                      ▼
            SABINE ROOM & MASTER
```

### Supported Topologies per Module
1. **1D String**: Clamped inharmonic string with stiffness.
2. **1D Bar**: Free-free Euler-Bernoulli beam (marimba, xylophone, chime).
3. **2D Membrane**: Circular tensioned membrane (drum skins, toms, kicks).
4. **2D Disc**: Free-edge circular plate with Chladni modes (cymbals, gongs, handpans, bells).
5. **2D Plate**: Rectangular Kirchhoff plate (metal plates, soundboards).
6. **Acoustic Tube**: Longitudinal fluid column with viscothermal and radiation losses.

---

## Architecture

The harness adheres strictly to the split-thread paradigm of [GRM Guitar](https://github.com/innermost47/grm-guitar-vst):

```text
  User Adjusts Sliders / Dropdowns
                │
                ▼
   ┌─── Message Thread (JUCE UI) ────────────────────────────────────────┐
   │  APVTS / Multi-Column Rack Editor + Full-Width 88-Key Piano         │
   └──────────────────────────────────┬───────────────────────────────────┘
                                      │ atomics / dirty flag
                                      ▼
   ┌─── Background Worker Thread (SolverThread) ──────────────────────────┐
   │  Calls solve_network(Settings, sampleRate, Model)                     │
   │  Solves cppgrm relational physics and computes modal matrices        │
   └──────────────────────────────────┬───────────────────────────────────┘
                                      │ Mailbox::post (lock-free)
                                      ▼
   ┌─── Real-Time Audio Thread (processBlock) ────────────────────────────┐
   │  Mailbox::take (lock-free pointer swap, zero allocation)            │
   │  Engine::updateModel(Model)                                          │
   │  Engine::noteOn / noteOff / render (4 coupled modal resonator banks) │
   └──────────────────────────────────────────────────────────────────────┘
```

---

## Project Layout

```text
grm-open-labs/
├── CMakeLists.txt                # Builds JUCE & cppgrm, checks instrument contract
├── harness/                      # The fixed generic plugin engine (never touched)
│   ├── InstrumentContract.hpp    # Universal types: ParamDef, Settings, Mode
│   ├── Theme.hpp                 # Sleek vector LookAndFeel + theme loader
│   ├── RoomDSP.hpp               # Shared Sabine FDN room reverberation module
│   ├── Mailbox.hpp               # Lock-free SPSC pointer swap
│   ├── SolverThread.hpp          # Background parameter watcher & solver thread
│   ├── PluginProcessor.h/cpp     # APVTS, MIDI dispatch, audio block
│   └── PluginEditor.h            # 6-column rack layout + 88-key piano
└── instruments/
    ├── example/                  # 4-Module coupled physical synthesizer
    │   ├── models/
    │   │   ├── parameters.hpp    # Parameter definitions (ParamDef list)
    │   │   └── model.hpp         # Model struct (4 module params, coupling, room)
    │   ├── core/
    │   │   ├── networks.hpp      # Parameter resolution & room configuration
    │   │   └── engine.hpp        # 4 coupled modal resonator banks + FDN room
    │   └── custom_theme.hpp      # (Optional) Instrument color skin
    └── custom/                   # Git-ignored directory for your private WIP models
```

---

## The Instrument Contract

To plug any physical model into GRM Open Labs, provide an instrument directory containing **4 mandatory headers**:

1. **`models/parameters.hpp`**: Returns `const std::vector<grm::ParamDef>& get_model_parameters()`. Declares continuous sliders (`Float`), dropdown menus (`Choice`), and toggle buttons (`Bool`).
2. **`models/model.hpp`**: Defines the `struct Model` holding precalculated physical data (frequencies, damping, coupling coefficients).
3. **`core/networks.hpp`**: Implements `void solve_network(const grm::Settings& s, double sampleRate, Model& outModel)`.
4. **`core/engine.hpp`**: Real-time DSP engine implementing:
   - `void prepare(double sampleRate, int samplesPerBlock)`
   - `void updateModel(const Model& model)`
   - `void noteOn(int midiNote, float velocity)`
   - `void noteOff(int midiNote)`
   - `void render(juce::AudioBuffer<float>& buffer)`

---

## Easy Custom Theming (`custom_theme.hpp`)

Users can reskin their instrument by creating a single optional `custom_theme.hpp` inside their instrument folder:

```cpp
#pragma once
#include "Theme.hpp"

namespace instrument {

inline grm::Theme get_instrument_theme() {
    grm::Theme t;
    t.windowBg       = juce::Colour(20, 16, 24);    // Deep violet background
    t.headerBg       = juce::Colour(34, 26, 42);    // Dark plum column headers
    t.accent         = juce::Colour(255, 0, 128);   // Neon pink rotary track
    t.headerText     = juce::Colour(0, 255, 230);   // Neon cyan labels
    t.pianoKeyDown   = juce::Colour(255, 0, 128);   // Keys light up in neon pink
    return t;
}

} // namespace instrument
```

If `custom_theme.hpp` is absent, the harness cleanly defaults to its built-in dark cyan theme.

---

## Build Instructions

### Prerequisites
- **CMake 3.22+**
- **Git**
- A **C++17** compatible compiler:
  - Windows: **Visual Studio 2022** (Desktop development with C++)
  - macOS: **Xcode 13+** / Clang
  - Linux: **GCC 9+** or **Clang 10+** (with ALSA, X11, and FreeType packages)

CMake automatically downloads [cppgrm](https://github.com/innermost47/cppgrm) and [JUCE](https://juce.com).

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
- **VST3**: `build/GrmOpenLabs_artefacts/Release/VST3/GRM POC Harness.vst3`  
  (Copy to your DAW VST3 folder).
- **Standalone**: `build/GrmOpenLabs_artefacts/Release/Standalone/GRM POC Harness.exe`  
  (Run directly for zero-DAW testing).

---

## Compiling Your Own Instrument

To build a private or custom instrument:

1. Create a directory inside `instruments/custom/` (e.g. `instruments/custom/my_flute/`).
2. Add `models/parameters.hpp`, `models/model.hpp`, `core/networks.hpp`, and `core/engine.hpp`.
3. Pass the folder path to CMake via `-DINSTRUMENT_DIR`:

```bash
cmake -B build -DINSTRUMENT_DIR="instruments/custom/my_flute"
cmake --build build --config Release
```

CMake checks that all 4 mandatory contract headers exist at configure time and configures MSVC / Clang paths automatically.

---

## License

This project is licensed under the **GNU Affero General Public License v3.0** (AGPL-3.0-or-later), matching the licensing of [cppgrm](https://github.com/innermost47/cppgrm) and [GRM Guitar](https://github.com/innermost47/grm-guitar-vst). See [LICENSE](LICENSE) for details.

JUCE is subject to its own licensing terms (GPLv3 or commercial license from Raw Material Software).