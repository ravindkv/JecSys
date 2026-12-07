# Input creation (`../jecsysdp2021033/` → `input/forfit/reprocess/`)

The input creation makes the pre-fit file `input/forfit/reprocess/jecdata<epoch>.root`
of each epoch from the inputs of the analysis groups, at the paths given in
`../jecsysdp2021033/docs/slide/jecsysdp2021033.tex`. It merges their graphs, derives the
FSR corrections (α extrapolation for every sample; for UL16 also the HT decomposition
method, HDM), the systematic sources and the JEC reference bands. The fit
(`../README.md`) reads that file.

It is a stage of its own, separate from the fit: its own Makefile, classes, executable,
settings, build products and tests, all below `input/`. With the fit it shares only the
common classes of the top level (`ConfigFile`, `Inputs`, `TextTools`, `CommandLine`,
`JecSysError`, `TdrStyle`) and the epoch registry `config/Inputs.json`.

It is the C++ port of the input macros of the UL16, UL17 and UL18 parts of DP-2021-033
(`../jecsysdp2021033`: `mk_reprocess.C`, `reprocess.C`, `softrad.C`, `softrad3.C`,
`globalFitSyst.C`). It reproduces their output (`test/README.md`). History: on
2026-11-19 the classes replaced the macros of jecsys, byte-identical to them; on
2026-12-07 they were moved to the DP-2021-033 macros, which differ per year. Both sets of
macros are in the git history and in their repositories.

## Run

From the repository root (every path in the settings is relative to it):

```bash
make inputs                  # the four epochs (= make -C input; -j runs them in parallel)
make -C input 2016GH         # one epoch
make -C input test           # unit tests + byte parity with the golden snapshots
input/jecMakeInputs -h       # options
input/jecMakeInputs -e all --outdir /tmp/x --snapshot /tmp/snap   # elsewhere, plus a copy after every step
input/jecMakeInputs -e 2016GH --steps softRadAlpha,softRad,globalFitSyst --file F.root   # some steps on a copy of 1_reprocess.root
```

## Layout

```
input/
├── Makefile           make [<epoch> | lib | bin | test | clean]
├── config/            <Class>.json: the settings of each class (TdrStyle.json: the CMS TDR style,
│                      also used by the DP figures of the fit)
├── header/  cpp/      the classes, flat (header/XYZ.h, cpp/XYZ.cpp); also the standalone CMS
│                      JEC classes CondFormats/JetMETObjects (interface/ in header/, src/ in
│                      cpp/; third-party, not edited) and prelude.h (see Build)
├── bin/               jecMakeInputs.cpp, built as input/jecMakeInputs
├── obj/               build products: libjecinput.a, libcondformats.a  (not in git)
├── test/              unit tests, parity.sh, README.md; golden/: the reference  (not in git)
├── prefit/            external inputs, read only  (not in git)
└── forfit/            outputs  (not in git)
    ├── reprocess/jecdata<epoch>.root   the pre-fit file of an epoch
    └── card/<corLevel>/<epoch>/        datacard, shapes and workspace (made by the fit)
```

The inputs are read where they are, from `../jecsysdp2021033` (the root `{dp}` of
`config/Inputs.json`): the files of `JERCProtoLab/Summer19UL1{6,8}/`, and of each part
its `rootfiles/` and its JEC text files (`CondFormats/JetMETObjects/data/`). Nothing is
copied.

`input/prefit/` is no longer read by this stage. Of its content only
`rootfiles/drawDeltaJEC_17UL_V2M4res_cp2_all_v4.root` is still used, by the fit (the pT
binning of the UL17 `hjesfit`, which is not in `../jecsysdp2021033`). The rest
(`DP2021033*/`, `jec/`, the other `rootfiles/`) was the input of the Run2combo setup
before 2026-12-07.

## The chain

`input/jecMakeInputs` runs the steps of `config/InputChain.json` for each epoch, in one
process, on the pre-fit file of the epoch:

| step | class (was) | settings | epochs | writes into the pre-fit file |
|---|---|---|---|---|
| `reprocess` | `Reprocess` (`reprocess.C`) | `Reprocess.json` | all | creates it (RECREATE): `<tier>/eta00-13/<type>_<sample>_a<alpha>`, the graphs of every sample, read, cleaned and corrected (uncleaned copies in `orig/`), with the event counts `counts_<sample>_a<alpha>`; `ratio/eta00-13/herr*`, `hjes`, `hrun1`, `hl1bias`, `hl2cos`, the JEC reference bands |
| `softRadAlpha` | `SoftRadAlpha` (`softrad.C`, as `softrad(0.0,1.3,true)`) | `SoftRadAlpha.json` | all | `<tier>/eta00-13/fsr/hkfsr_<method>_<sample>` and `..._eig<i>`: k_FSR = dR/dα from the α dependence |
| `softRad` | `SoftRad` (`softrad3.C`, as `softrad3(0.0,1.3)`) | `SoftRad.json` | UL16 | `hdm_<method>_<sample>`, `fsr/hkfsr3_<method>_<sample>[<component>]`: FSR corrections with HDM, \|η\| < 1.3 |
| `globalFitSyst` | `GlobalFitSyst` (`globalFitSyst.C`) | `GlobalFitSyst.json` | all | `ratio/eta00-13/sys/`: multijet JER (`jer_multijet`), photon scale from the Zee mass (`zee_gamjet_eig<i>`), hadW fit probability (`hadw_*_fitprob*`, not UL17) |

Which samples, types and bands exist differs per year (e.g. UL17 has no hadW, no
inclusive jets and no PF fractions, and only UL16 has `herr_l2l3res` and `herr_dp`); all of that is
in the era blocks of the JSON files. What the DP macros write but no fit or DP figure
reads was not ported (the `_doc` of each JSON file lists it): the zjet sample of
`jme_bplusZ` and its flavour samples, with it `softrad3(0.0,2.5)` and \|η\| < 2.5, the
dijet response, the Z mass histograms, `hruncl`, the L1 systematics and the flavour JEC
bands.

`reprocess` creates the file and the later steps update it in place, as the macros did.
A later step must therefore not run twice on the same file (it would add key cycles):
`--steps` without `reprocess` is for a fresh copy, a golden `1_reprocess.root` say.

| class | role |
|---|---|
| `InputChain` | the steps of `InputChain.json` (was `mk_reprocess.C`); builds every step first, so all settings are checked before a file is touched; timing, snapshots |
| `InputStep` | the step interface, and shared tools (opening files, typed settings access, ROOT constants such as `"kRed+1"` via `TdrStyle::rootConstant`) |
| `ReprocessSettings` | the typed settings of `Reprocess.json` |
| `SampleTable` | the samples and the product table (which tier, eta bin, type and alpha exist per sample) |
| `GraphMaker` | part 1 of `reprocess`: one graph per tier, eta bin, type, sample and alpha |
| `JecBands` | part 2 of `reprocess`: the JEC reference bands, with `JecInverter` and `CorrectorCache` (one shared `FactorizedJetCorrector` per list of tags) |
| `GraphTools` | the graph helpers of `tools.C` (`diffGraphs`, `ratioGraphs`, `mergeGraphs`), bit-identical to them |
| `SoftRadAlpha`, `SoftRad`, `GlobalFitSyst` | the steps of the same names |

`TdrStyle` (the CMS TDR style of `TdrStyle.json`, was `tdrstyle_mod15.C`) is a class of
the top level since 2026-12-07, because the DP figures of the fit use it too.

## Settings

`config/<Class>.json` holds every number, name, path and table of a class; the code holds
the logic.

* The layout is that of the fit's configs: `default` ← `eras` ← `epochs` (JSON merge
  patch). A key of an era or epoch block that is not in `default` is an error (a typo).
  `null` in `default` means "set per era or epoch", and a `null` left after the merge is
  an error naming the epoch. Keys that start with `_` are notes.
* Every class parses its settings into a typed structure when it is built. A wrong key,
  type or value stops `jecMakeInputs` before any file is opened.
* Object names inside the input files are templates in Python `str.format` syntax, e.g.
  `{tierName}/eta_{eta1x10:02.0f}_{eta2x10:02.0f}/{name}_zmmjet_a{alpha100:1.0f}`
  (`textTools::formatTemplate`).
* Paths are relative to the repository root and start with a root of
  `config/Inputs.json`: `{dp}` (`../jecsysdp2021033`), `{forfit}`
  (`input/forfit/reprocess`).
* `config/Inputs.json` says *what* to read for an epoch (its era, its correction level,
  its pre-fit file); `<Class>.json` says *how*. The code never compares epoch or era
  names: differences between years are overrides in the JSON.
* Scope: the four epochs of `config/Inputs.json`, each at the correction level of its DP
  part (`L1L2L3Res` for UL16, `L1L2Res` for UL17 and UL18). Branches of the macros that
  none of them used (other IOVs, other correction levels, alternative modes) were not
  ported; the `_doc` of each JSON file lists them.

What needs a code change, and what does not:

| change | where |
|---|---|
| a new epoch or era, a new input file or object name | `config/Inputs.json` and the era/epoch blocks |
| JEC tags, luminosities, uncertainty sources | `Reprocess.json` (`jec`) |
| cuts, pT ranges, minimum events, maximum errors, points removed by hand | `Reprocess.json` (`cleaning`, `snipe`) |
| which sample × type × α combinations exist | `Reprocess.json` (`products`) |
| mass or recoil correction parameters and functional forms | `Reprocess.json` (`corrections`, TF1 formula strings) |
| marker styles, colours, the TDR style | `Reprocess.json` (`style`), `TdrStyle.json` |
| the α fits of k_FSR (ranges, functions) | `SoftRadAlpha.json` |
| the HDM model constants and functions | `SoftRad.json` |
| order and arguments of the steps, which steps an era runs | `InputChain.json` |
| a new kind of graph operation, a new cleaning rule, a new band | C++ |
| a new step | a class implementing `InputStep`, its JSON, and a line in `InputChain.cpp` |

Names, paths, numbers, lists, tables and TF1 formula strings go in JSON; control flow,
band arithmetic and ROOT object handling stay in C++. JSON is not meant to become a
programming language.

## JEC inversion

The JEC bands of `reprocess` need about 10k JEC values per epoch at a *corrected* pT:
the correction c(x) at the raw pT x with x·c(x) = pT(corr), where c is
`FactorizedJetCorrector::getCorrection()` at (η, x, ρ, jet area). `jec.inversion` in
`Reprocess.json` (or `--jec-inversion`) chooses how x is found (`JecInverter`):

| mode | how | output |
|---|---|---|
| `getx` | `TF1::GetX` on [5, 6500] GeV for every call, as `reprocess.C` | the reference |
| `memo` (default) | the same, but a repeated call (same corrector, η, pT, ρ) is answered from a cache | identical to `getx` |
| `secant` | a float-aware secant, with the cache and a `GetX` fallback | not byte-identical |

With the DP chain the inversion is no longer the bottleneck (2026-12-07): `reprocess`
takes 0.4 to 0.7 CPU seconds per epoch with `getx`, 0.35 to 0.6 with `memo` (UL16: 988
of the 9880 and 7904 inversions are repeats; UL17, UL18: none), 0.2 to 0.4 with `secant`.

Why `getx` is slow, and why the faster modes are safe:
* `GetX` scans [5, 6500] in 100 steps before it bisects towards 1e-10: ~48 evaluations of
  c per inversion. But c returns a `float` (6e-8 relative), so x·c(x) is a staircase
  and most of that precision is not real.
* The cache keys are exact doubles: a repeated call computes its arguments with the
  same expressions, so it hits exactly. The shared correctors are safe because every
  evaluation sets η, pT, ρ and area again.
* The secant starts with two fixed-point steps from x = pT(corr) / c(pT(corr)), which
  land within ~1 %, then takes secant steps. It stops on a plateau of the staircase or
  at a step of 1e-9, and returns the c with the smallest residual (~5 evaluations per
  inversion). In ~1 % of the cases the root lies on the edge between two neighbouring
  float values of c, the secant bounces, and `GetX` decides after 30 steps.
* `secant` changes 1 of the 1630 objects of `1_reprocess.root` for UL16 (`herr_dp`), 8
  of 173 (UL17) and of 977 (UL18), all JEC band histograms, by at most 2e-8 relative:
  the float precision of the JEC. Either side of a step is a valid root.

## ROOT state

The classes reproduce the macros' use of ROOT's global state on purpose, because it
decides the bytes that are written. Changing any of it changes the output; do that as a
separate change, with new goldens.
* `TH1::AddDirectory` must be on (ROOT's default). `InputChain::run` turns it on again,
  because the shared `runMain()` turns it off for the fit. Otherwise new histograms
  lose a flag of their function list and the files differ.
* The current directory at every `Clone`, `ProjectionX/Y`, `ProfileX` and `new TH1`
  follows the macro: it decides which file owns the object, and a later `ProfileX` of
  the same name reuses it. Event counts given as a TH2 are rebinned in place, in the
  memory of the input file (`countsRebinX`), as the macro did.
* New histograms take their attributes from `gStyle`. `reprocess` is the first
  `setTDRStyle()` call of a fresh ROOT session (`TdrStyle::setAsFirst`, also when an
  earlier epoch ran in the same process). The later steps have the style of the second
  and later calls, whose `TStyle` takes the axis defaults of ROOT's last predefined
  style (`TdrStyle::setAsInChain`).
* `TH1::SetBinContent` counts entries, so the number and order of the calls matter.
* `SoftRadAlpha` fits with TMinuit (`MinimizerOptions::SetDefaultMinimizer("Minuit")`
  for the duration of the step, hence `-lMinuit`) and reads the covariance from
  `gMinuit`, as `softrad.C` did under ROOT 6.28. ROOT 6.40 uses Minuit2 by default, which
  gives other fits.

## Tests

`make -C input test` runs the unit tests (`test/testGraphTools.cpp`,
`test/testInputSettings.cpp`; no input files needed) and `test/parity.sh`. The parity
test runs the whole chain for the four epochs in one process, from scratch, and compares
the file after every step with the golden snapshots in `test/golden/` object by object,
every key cycle, streamed bytes (`../jecCompare --bytes --complete`). All are identical,
with `memo` and with `getx` (`INVERSION=getx`).

The goldens were made by this chain on 2026-12-07, after a comparison with per-step
snapshots of the DP chain itself (its macros under ROOT 6.28): `reprocess` agrees to
≤ 4e-13, `softRad` and `globalFitSyst` exactly, `softRadAlpha` to ≤ 3e-3, the difference
of Minuit between ROOT 6.28 and 6.40 (the macros run under 6.40 give exactly our output).
`test/README.md` has the details and how to remake the goldens. The goldens are not in
git: keep a copy.

## Build

* `input/Makefile` builds `obj/libjecinput.a` from `cpp/*.cpp`, `obj/libcondformats.a`
  from the CMS JEC classes, and `jecMakeInputs`. It includes the shared headers with
  `-I../header` and links `../obj/libjecsys.a`, which it builds with the top-level make,
  and `-lMinuit`.
* The CMS JEC classes compile with plain `g++` given two adjustments, without editing
  them: `header/prelude.h` is force-included (`#include <iostream>` and
  `using namespace std;`, which two of their files rely on and which cling provided), and
  `Utilities.cc` is left out because `JetCorrectorParameters.cc` includes it (hence
  `-Icpp`).
* Keep `-O2` and add neither `-ffast-math` nor `-march=native`: FMA contractions would
  change the last bits of the results, and the parity test compares bytes.

Performance (2026-12-07, shared machine): 0.6 to 1.2 CPU seconds per epoch, most of it in
`reprocess`. The wall-clock time is dominated by reading the inputs from AFS (about 35 s
for the four epochs with a cold cache, a few seconds with a warm one). Building the stage
from scratch takes about a minute.

## Open items

From `../toDo.txt`:
* One output file per step instead of updates of one shared `jecdata<epoch>.root`; then
  `forfit` in `config/Inputs.json` points to the new files (F8).
* `reprocess` recreates its output before it has checked its inputs (F8).
* `SoftRad` keeps the `getY()` of `softrad3.C`, which returns the first point in the pT
  bin, not the closest one (A1).
