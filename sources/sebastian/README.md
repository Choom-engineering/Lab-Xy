# Sebastian

Sebastian (CE-08, Bradbury Apartments Instruments), the binaural hybrid
polysynth VST, as an Open-XY machine for the OP-XY. ID `sebastian`.

**The sound.** Each voice is two ears, left and right, each one engine of the
plugin: DDS1 plays the plugin's sixteen waves (rebuilt from their spectra,
band-limited per octave) and morphs to the next one, with Super adding two
detuned copies; DDS2 adds a saw, square, triangle or noise, tuned -24..+24
semitones, with ring and cross-modulation; a 24 dB ladder with resonance and
drive is swept by its own AD envelope and the keyboard; Drift walks each ear's
pitch. Binaural detunes the ears up to 12 cents each way and sets their filters
apart. Everything runs in fixed point (the OP-XY has no floating point). The
OP-XY's own amp envelope, filter, LFOs, chords, arpeggiator and effects take
over from the plugin's.

**The controls.** Page 1: Wave, Morph, Cutoff, Reso. Page 2: Binaural, Drift,
Env Amt, Osc 2. Shift row: Super, Shape 2, Tune 2, Ring / XMod, F Attack,
F Decay, Drive. The twenty factory sounds come from the plugin's own list
(`tools/plugin/presets.txt`), converted by `tools/definition.py`.

**The screen.** An engraved tree with a broad, dense crown, cut into scanlines
(`tools/tree.py`), glowing like phosphor in greys: a dim halo between its lines,
each line shivering a little, an old tube's flicker now and then. (An owl and an OFF WORLD badge for its sides are kept in
`tools/build_assets.py` behind `SIDE_MARKS`, off.)
Opening the page engraves it from the ground up; Cutoff lights it, Drift sways
its crown; while a note plays a band of light climbs it and it splits into two
trees, even lines for the left ear and odd for the right, as far apart as
Binaural detunes them.

**Regenerate** after changing the waves, the tree or the sounds:

```sh
python tools/build_assets.py   # tables.h, tree.h, panel.svg.fragment (needs numpy, pillow)
python tools/definition.py     # definition.json
```

**Status.** Host tests pass (`python ../open-xy/sdk.py test --machine .`). The
host CPU estimate is about 13,000 to 15,000 Blackfin instructions per voice block
at the heaviest setting (it varies between runs), under the 15,000 aim. Both
ears' ladders run side by side in one loop, with the mix folded in, and the
oscillators skip cross-modulation when XMod is off. It still needs the hardware
measurement before a catalog submission.

## Develop (from the SDK template)


Keep the [SDK](https://github.com/etcetc000/open-xy) beside this repository as
`../open-xy`, on `staging`; adjust the commands if yours is elsewhere. The
[first-machine guide](https://github.com/etcetc000/open-xy/blob/staging/docs/first-machine.md)
covers prerequisites. Read the
[core machines](https://github.com/etcetc000/open-xy-core-machines) as worked
examples and the [machine API](https://github.com/etcetc000/open-xy/blob/staging/docs/api.md)
for the supported interfaces. Follow the
[UX conventions](https://github.com/etcetc000/open-xy/blob/staging/docs/ux.md);
Macro Osc is the two-page reference. Synth starters with five to eight controls
use the [shared header](https://github.com/etcetc000/open-xy/blob/staging/docs/display.md#two-page-header):
keep its SVG block and update the labels/value captions with your controls.
Columns without alternates repeat the same saved parameter on both rows.
Agent instructions are in [AGENTS.md](AGENTS.md).

Build and audition the synth in the browser:

```sh
python ../open-xy/sdk.py preview --machine . --out ../previews/sebastian-001
python ../open-xy/tools/serve_harness.py --preview ../previews/sebastian-001
```

For synth previews, the workbench's **Graphics** selector compares Colorful and
Grayscale with the same sound and animation code. To control grayscale yourself,
declare SDK 1.5 and `"graphics": {"grayscale": "panel.grayscale.svg.fragment"}`
in machine.json and supply that SVG fragment. Follow the SDK's
[grayscale artwork contract](https://github.com/etcetc000/open-xy/blob/staging/docs/display.md#grayscale-artwork).
Already-grayscale originals remain unchanged; without a variant, the installer
converts colors automatically. Effects retain their stock screens.

```sh
python ../open-xy/sdk.py test --machine . --cxx clang++ --host-cxx g++
```

Extend `tests/` as the machine's behavior grows. The starter is a minimal
implementation, not a finished instrument. Keep generated output outside this
repository. The generated workflow checks source, sound tests and synth previews
on Linux, and compiles the native module on Windows; it never uses a device.
Its `OPEN_XY_REF` starts at `staging`; pin a compatible SDK commit for a release.

## Hardware and publication

Check the machine on the device with [QA.md](QA.md): one pass, top to bottom,
in one project. Host tests can't hear the sound or see the screen. Keep it in
step with the machine: its controls, and sections for its own behavior.

Follow the SDK's [firmware build guide](https://github.com/etcetc000/open-xy/blob/staging/docs/build.md)
and [hardware profiling workflow](https://github.com/etcetc000/open-xy/blob/staging/docs/profiling.md).
Keep firmware and stock content outside every checkout. Commit the machine,
build with profiling enabled, install when authorized and collect a run
(see its "Collect a run" section). Run `sdk.py profile report` and inspect both
average CPU (`block_percent`) and worst observed block CPU (`peak_percent`).
The peak is the largest measured block across all settings and captures, never
an average of peaks. A clipped peak cannot be published as an exact measurement.
Aim for at most 3.5% of the block budget for both average and peak CPU;
exceeding either recommendation warns but does not reject the submission.
The host estimate printed by `test` cannot substitute for those measurements.

For the builder, follow [catalog submission](https://github.com/etcetc000/open-xy/blob/staging/docs/catalog.md#submit-a-machine).
Every new or changed draft/published entry needs a hardware CPU record tied to
its pinned commit, including average and peak CPU. Copy the complete `cpu` member
from the generated `catalog-cpu.json` into the catalog entry before submitting.
Existing captures can be reprocessed offline to add the peak; no new device run
is needed if the exact source and measured package still match.
Hardware validation may be performed by a maintainer if you
do not own an XY. Publication remains pending until that evidence is available.

The generated starter is covered by [LICENSE](LICENSE). Preserve notices for
code you reuse and include the licences of any dependencies or ports.
