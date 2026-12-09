# DeVerb

A spectral de-reverb plugin (VST3 / AU / Standalone), built with JUCE.

It estimates the "tail" of room reverberation in each frequency bin — based on
how loud that bin was a short time earlier and how fast the room is assumed to
decay (RT60) — and subtracts that predicted tail, leaving the direct/early
sound mostly intact. It's a cleanup tool, not a creative reverb.

## Parameters
- **Amount** — how aggressively to subtract the predicted reverb tail
- **Room Decay (RT60)** — how long the room rings out; set this to roughly
  match the room the recording was made in (small room ≈ 0.3–0.6s, larger/
  live room ≈ 0.8–1.5s+)
- **Early/Late Split** — where "direct sound" ends and "late reverb" begins
  (ms)
- **Max Reduction** — a safety ceiling (dB) on how much any bin can be turned
  down, to avoid watery/artifacty extremes
- **Smoothing** — time-smooths the gain to reduce musical-noise artifacts
- **Mix** — dry/wet
- **Output Gain**
- **Listen To Removed** — solos what's being subtracted, for tuning by ear

Latency is one FFT window (2048 samples), reported to the host for
auto-delay-compensation.

## Already built & tested here
A Linux VST3 and standalone app were already compiled and verified in this
environment: it reconstructs the input almost exactly at Amount = 0, reduces
the reverb tail in gaps between words by roughly 14–24 dB depending on
settings, stays numerically stable across 44.1/48/96 kHz and extreme
parameter values, and has no missing shared-library dependencies.

## Getting Windows and Mac builds
This environment can only compile Linux binaries directly, so **Windows and
macOS builds run via the included GitHub Actions workflow**
(`.github/workflows/build.yml`), which builds all three platforms from
source every time you push:

1. Create a new (can be private) GitHub repository.
2. Push this folder to it:
   ```
   git init
   git add .
   git commit -m "Initial commit"
   git branch -M main
   git remote add origin <your-repo-url>
   git push -u origin main
   ```
3. Go to the repo's **Actions** tab on GitHub — a "Build DeVerb" run starts
   automatically (takes about 5–10 minutes, mostly spent compiling JUCE).
4. When it finishes, open the run and download the artifacts at the bottom
   of the page:
   - `DeVerb-windows-vst3` → `DeVerb.vst3` + `DeVerb.exe`
   - `DeVerb-macos-vst3-au` → `DeVerb.vst3`, `DeVerb.component` (AU), `DeVerb.app`
   - `DeVerb-linux-vst3` → `DeVerb.vst3` + standalone binary

## Installing
- **Windows**: copy `DeVerb.vst3` to `C:\Program Files\Common Files\VST3\`
- **macOS**: copy `DeVerb.vst3` to `~/Library/Audio/Plug-Ins/VST3/`, and
  `DeVerb.component` to `~/Library/Audio/Plug-Ins/Components/` for AU hosts
  (e.g. Logic)
- **Linux**: copy `DeVerb.vst3` to `~/.vst3/`

Or just run the Standalone app directly — no DAW needed, useful for quick
before/after listening on a single file via your system's audio I/O.

## Building locally yourself (optional)
Requires CMake ≥ 3.22 and a C++17 compiler.
```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target DeVerb_VST3 DeVerb_Standalone
```
The first configure step downloads JUCE (~400 MB) via `FetchContent`.
