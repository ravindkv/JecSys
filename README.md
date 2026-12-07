# JecSys

Run 2 UL L3Res global fit of the CMS jet energy corrections, for the epochs 2016BCDEF,
2016GH, 2017BCDEF and 2018ABCD. It is the refactored version of
[jecsysdp2021033](../jecsysdp2021033): it reproduces the per-year global fits and figures
of CMS-DP-2021/033 (the UL16, UL17 and UL18 parts; the Run 2 combination is not ported).

| epoch | era | correction level | model | χ² / ndf | DP figure |
|---|---|---|---|---|---|
| 2016BCDEF | UL16APV | L1L2L3Res | `JesModel9` | 96.4168 / 151 | doubly shifted |
| 2016GH | UL16 | L1L2L3Res | `JesModel9` | 164.494 / 252 | doubly shifted |
| 2017BCDEF | UL17 | L1L2Res | `JesModel2` | 185.874 / 63 | shifted |
| 2018ABCD | UL18 | L1L2Res | `JesModel9` | 143.899 / 138 | shifted |

The package has two halves, and the directories follow the data:

```
../jecsysdp2021033/  ──►  input/forfit/                   ──►  output/postfit/
external inputs           reprocess/: pre-fit files            fit results, DP figures
(read only)               card/: datacards, workspaces         made by runFit
                          made by input/jecMakeInputs and by runFit
```

| half | what it does | how it is written |
|---|---|---|
| **input creation** (`input/`) | merges the inputs of the different groups, derives the FSR corrections and the systematic sources; writes `input/forfit/reprocess/jecdata<epoch>.root` | compiled C++ in `input/` (`header/`, `cpp/`, `bin/`); settings in `input/config/` |
| **fit** (top level) | turns that file into a datacard, fits it, writes results, plots and the DP figures | compiled C++ in `header/`, `cpp/`, `bin/`; settings in `config/` |

The fit half is organised like the Higgs
[combine](https://github.com/cms-analysis/HiggsAnalysis-CombinedLimit/) tool:
**datacard → workspace → fit methods**. It replaces the macros `globalFitL3Res.C` of the
three DP parts and gives the same fits and figures (see [Tests](#tests)).

## Run

```bash
source runMe.sh       # everything: make -C input && make && ./runFit -e all
```

or step by step:

```bash
make inputs           # input creation for the four epochs   (= make -C input)
make -C input 2016GH  # ... or one epoch: writes input/forfit/reprocess/jecdata2016GH.root
make -C input test    # tests of the input creation
make                  # builds the fit half
./runFit -h           # options, and the epochs of config/Inputs.json
./runFit -e 2016GH    # card -> workspace -> fit -> plots and DP figure
./runFit -e all       # all epochs, reference IOVs first
```

Requirements: ROOT 6 with Minuit, a C++17 compiler, `nlohmann/json.hpp` (set
`JSON_INC=<dir>` for `make` if it is not in a default include path). JecSys must sit
next to `jecsysdp2021033` (the root `{dp}` of `config/Inputs.json`): the input creation
reads its inputs from there, the paths of
`../jecsysdp2021033/docs/slide/jecsysdp2021033.tex`. One file is still read from
`input/prefit/`: the pT binning of the UL17 `hjesfit`
(`rootfiles/drawDeltaJEC_17UL_V2M4res_cp2_all_v4.root`).

Only code and configuration are in git. Everything in `input/prefit/`, and the `.root`
and `.txt` files in general, are ignored and must be copied in (see `input/README.md`).
The DP reference was made with ROOT 6.28 (LCG_104); JecSys is built and tested with
ROOT 6.40. The fits agree to the precision of Minuit between the two versions (see
[Tests](#tests)).

## Input creation (`input/prefit/` → `input/forfit/reprocess/`)

**See [`input/README.md`](input/README.md).** In short: `input/jecMakeInputs` merges
the results of the analysis groups (multijet, γ+jet, Z+jet, hadW, inclusive and PF jets)
into one pre-fit file per epoch, with the FSR corrections (α extrapolation; HDM for UL16),
the systematic sources and the JEC reference bands. It is a stage of its own
(`input/Makefile`, `input/config/`, `input/header/`, `input/cpp/`, `input/bin/`,
`input/test/`) that shares only the common classes and `config/Inputs.json` with the fit.
It replaces the ROOT macros of the DP parts (`mk_reprocess.C`, `reprocess.C`,
`softrad.C`, `softrad3.C`, `globalFitSyst.C`) and reproduces their output.

## Fit half

`runFit` runs four steps. Each is also an executable of its own.

| step | command | reads | writes |
|---|---|---|---|
| card | `./jecMakeCard -e 2016GH` | `input/forfit/reprocess/jecdata2016GH.root`, `config/MakeCard.json` | `input/forfit/card/L1L2L3Res/2016GH/datacard.txt`, `shapes.root` |
| workspace | `./jecWorkspace input/forfit/card/L1L2L3Res/2016GH/datacard.txt` | the card, `config/<physicsModel>.json` | `input/forfit/card/L1L2L3Res/2016GH/workspace.root` |
| fit | `./jecFit input/forfit/card/L1L2L3Res/2016GH/workspace.root` | the workspace | `output/postfit/L1L2L3Res/2016GH/fit.root`, `result.json` |
| plot | `./jecPlotFit output/postfit/L1L2L3Res/2016GH/fit.root -e 2016GH` | `fit.root`, its workspace, the pre-fit file, `config/DpFigure.json` | in `plots/`: `fit_prefit.pdf`, `fit_postfit.pdf`, `fit_pf.pdf`, `fit_pulls.pdf`, `globalFitL3res_doublyshifted.pdf` |

The directories carry the correction level of the epoch: `L1L2L3Res` for UL16,
`L1L2Res` for UL17 and UL18 (`output/postfit/L1L2Res/2018ABCD/...`).

* **Datacard** (`doc/datacard.md`): a text table of channels × nuisances. A channel is
  one graph, e.g. `ptchs_gamjet` or `chf_pfjet`. It is generated; edit
  `config/MakeCard.json`, not the card. `shapes.root` holds the graphs as they enter
  the fit (FSR correction applied) and the nuisance histograms.
* **Workspace**: one self-contained file with the card, every object it refers to and
  the physics model. It can be archived or sent to someone to reproduce a fit.
* **Physics model**: `physicsModel` of the epoch in `config/Inputs.json`. `JesModel9`
  is the 9-parameter detector and fragmentation model (UL16, UL18), `JesModel2` the
  2-parameter model of the UL17 fit (absolute scale and single-pion response, fixed
  offset term, no PF fractions). Parameters, start values and shape constants are in
  `config/<model>.json`.
* **FSR**: per sample in `config/MakeCard.json`: `alpha` (k_FSR from the α dependence,
  `softrad.C`: R / (1 + α_eff·k_FSR)), `hdm` (the HT decomposition method, `softrad3.C`:
  R + ΔR; UL16 Z+jet and multijet) or `none`.
* **Reference IOV**: 2016GH takes four hadW nuisances from 2016BCDEF, and its inclusive
  jets are compared with the JES of the 2016BCDEF fit (`sys/hjesfit` and its
  eigenvectors, from `output/postfit/L1L2L3Res/2016BCDEF/fit.root`). Its card says so
  (`shapes hadw_... ../2016BCDEF/shapes.root`), and `jecMakeCard -e 2016GH` fails with a
  message if that card or fit does not exist. `-e all` does the reference IOVs first.

### The fit

```
χ² = Σ_channels Σ_points [(data + Σ_s θ_s·shift_s(pT) − model(pT; p)) / σ]²
   + Σ_s θ_s²        one unit Gaussian constraint per nuisance
   + Σ_k p_k²        penalty on the model parameters
```

Three kinds of channel (`kind` row of the card):

| kind | what is compared |
|---|---|
| `response` | data with the model divided by the closure reference |
| `multijet` | as `response`, after multiplying the data by the model at the recoil pT |
| `pfFraction` | a PF energy fraction with the model's prediction, with a dead zone `delta` |

It is minimised with TMinuit (`MINI`).

### Fit methods and cross-checks

```bash
W=input/forfit/card/L1L2L3Res/2016GH/workspace.root
./jecFit $W                                                             # FitDiagnostics (default)
./jecFit $W --mask '.*_hadw' -n noHadW                                  # leave channels out
./jecFit $W --setParameters p8Flv=0 --freezeParameters p8Flv -n noFlv   # fix a parameter
./jecFit $W -M GoodnessOfFit -t 200                                     # χ² per channel, p-value from toys
./jecFit $W -M Impacts                                                  # effect of each nuisance on the JES
./jecFit $W -M MultiDimFit -P p0Trk                                     # χ² scan of a parameter
```

`--mask` and `--freezeParameters` take regular expressions; a pattern that matches
nothing is an error. `-n <label>` is added to the output file names, so a cross-check
does not overwrite the nominal result. The same options work with `runFit`.

Several cards can be fitted together:

```bash
./jecCombineCards 2016BCDEF=input/forfit/card/L1L2L3Res/2016BCDEF/datacard.txt \
                  2016GH=input/forfit/card/L1L2L3Res/2016GH/datacard.txt \
                  --decorrelate 'fsr_.*' -o input/forfit/card/L1L2L3Res/Run2016/datacard.txt
```

Nuisances with the same name become one parameter; `--decorrelate` keeps the matching
ones separate. The model parameters are shared by all channels, which is not what a
combined Run 2 fit needs yet (`toDo.txt` F3).

### Results

`output/postfit/<corLevel>/<epoch>/fit.root` (plots in `plots/` next to it):

| path | content |
|---|---|
| `ratio/eta00-13/sys/` | `emat`, `vpar`, `verr`, `h2emat`, `h2cov`, `h1par`, `hjesfit`, `hjesfit2`, `hjesfit_eig<i>`, `hjesfit_par<i>`, `eigvec`, `eigmat` |
| `ratio/eta00-13/fsr/` | `hkfsr2_<channel>`, `hkfsr2_<channel>_eig<k>`: refitted FSR corrections (HDM channels) |
| `prefit/`, `postfit/`, `model/` | graphs per channel, for plotting |
| `_meta/fit/` | the result as JSON, the datacard |

The objects under `ratio/eta00-13/` have the names `globalFitL3Res.C` used when it
wrote them into `jecdata<epoch>.root`. The fit no longer modifies that file, so a tool
that read the fit result from `jecdata<epoch>.root` has to read `fit.root` instead.
`result.json` has the χ², the parameters and the nuisances in readable form.

### DP figures

The plot step also draws the global-fit figure of CMS-DP-2021/033 for the epoch
(`DpFigure`, `config/DpFigure.json`), `plots/globalFitL3res_<figure>.pdf`:

* **shifted** (UL17, UL18): the post-fit data points (data + the fitted nuisance shifts)
  with the fitted JES, its ±1σ band (dotted) and the JES bands of the pre-fit file
  (`herr`, cyan; `herr_ref`, yellow). Multijet is also shown at the recoil pT (grey
  triangles), inclusive jets times the JES of the reference IOV.
* **doubly shifted** (UL16): the same with data and fit multiplied by the closure
  reference (L1L2L3Res) and the bands by the new JES (`herr_dp`).

Everything that differs between years (lumi text, which figure, selection text, legend
headers, marker sizes, inclusive jets) is an era or epoch override in
`config/DpFigure.json`. The figures are drawn with the CMS TDR style of
`input/config/TdrStyle.json` (`TdrStyle`, shared with the input creation). To redraw
them from an existing fit: `./jecPlotFit output/postfit/L1L2Res/2018ABCD/fit.root -e 2018ABCD`.

## Layout

```
Makefile                 the fit stage: obj/libjecsys.a and one executable per file in bin/; "make inputs", "make test"
runMe.sh                 the whole chain
bin/                     runFit, jecMakeCard, jecWorkspace, jecFit, jecCombineCards, jecPlotFit, jecCompare
header/  cpp/            the classes of the fit half and the shared ones, flat, one class per file pair
config/                  Inputs.json (epochs, roots; shared), MakeCard.json (channels, nuisances),
                         JesModel9.json, JesModel2.json (models), DpFigure.json (DP figures)
test/                    unit tests, parity test
doc/                     datacard.md; implementation notes prompt_minicombine_phase_*.txt
toDo.txt                 open items
input/                   input creation, a stage of its own (input/README.md): Makefile, config/,
                         header/ cpp/ bin/, obj/, test/
input/prefit/            external inputs                                   (not in git)
input/forfit/            reprocess/jecdata<epoch>.root, card/              (not in git)
output/postfit/          fit results and plots                             (not in git)
obj/                     build products                                    (not in git)
```

Main classes of the fit half:

| class | role |
|---|---|
| `Inputs` | epoch registry (`config/Inputs.json`); the roots (`{prefit}`, ...); builds every output path |
| `MakeCard` | pre-fit file → datacard + shapes |
| `Datacard` | read, write, validate and combine cards |
| `Workspace` | the frozen fit problem |
| `PhysicsModel`, `JesModel9`, `JesModel2`, `ShapeFunction` | the models and their functional forms; `makePhysicsModel` builds one by name |
| `Channel` | one data set and its χ² rule (response, multijet, PF fraction) |
| `Chi2Function` | the χ²; const, no global state |
| `FitMinimizer` | TMinuit |
| `FitMethod` | `FitDiagnostics`, `GoodnessOfFit`, `Impacts`, `MultiDimFit` |
| `FitPlotter` | control plots from `fit.root` (pre-/post-fit, PF fractions, pulls) |
| `DpFigure` | the DP-2021-033 figures from `fit.root`, the workspace and the pre-fit file |
| `TdrStyle` | the CMS TDR style (`input/config/TdrStyle.json`), canvas, CMS label, legends; shared with the input creation |
| `InputFile`, `OutputFile` | ROOT files; outputs are written to `x.tmp` and renamed on success |
| `ConfigFile` | JSON with `default` ← `eras` ← `epochs` overrides; unknown keys are errors |

Conventions (both stages):
* One main class per file pair, named after the class (`header/MakeCard.h`,
  `cpp/MakeCard.cpp`), and one configuration file per configurable class, with the same
  name (`config/MakeCard.json`, `input/config/SoftRad.json`), read only by that class.
* `config/Inputs.json` says *what* to read for an epoch; `<Class>.json` says *how*. The
  code never compares epoch or era names: differences between years are era and epoch
  overrides in the JSON. Nothing is configured by editing code.
* camelCase for functions, variables and JSON keys, PascalCase for classes and files,
  trailing `_` for data members, acronyms written as words (`JecBands`, `refIov`).
* ROOT object names inside the files (`ratio/eta00-13/mpfchs1_zjet_a100`, `sys/emat`)
  keep their jecsys names: they are the data contract between the stages and with
  older notes. So do the vendored CMS JEC classes and the external input files.
* Dependencies are passed in constructors; no singletons. Errors are thrown as
  `JecSysError` with context (file, object, epoch) and end the program with a message
  and exit code 1.
* Comments such as "was globalFitL3Res.C:1308" or "as reprocess.C" give the origin of a
  number or a behaviour in the removed macros (see the git history or jecsys).

### Changing things

| to | edit |
|---|---|
| add or change an epoch | `config/Inputs.json`, and the era/epoch blocks of the configs |
| change the input creation (files, cuts, JEC tags, ...) | `input/config/<Class>.json`; see `input/README.md` |
| change samples, methods, a scale uncertainty, a PF pT range | `config/MakeCard.json` (era and epoch overrides in the same file) |
| change a model start value or shape constant | `config/JesModel9.json`, `config/JesModel2.json` |
| change the model of an epoch | `physicsModel` in `config/Inputs.json` |
| change a DP figure (texts, ranges, styles, bands) | `config/DpFigure.json` |
| add a physics model | a class implementing `PhysicsModel`, registered in `makePhysicsModel` |
| add a kind of channel | a class implementing `Channel`, plus its name in `ChannelKind` |
| add a fit method | a class implementing `FitMethod`, registered in `makeFitMethod` |

## Tests

```bash
make test             # the fit
make -C input test    # the input creation (input/README.md)
```

`make test` runs the unit tests (`test/test*.cpp`, no input files needed) and the parity
test (`test/parity.sh`). The parity test fits the four epochs from frozen pre-fit files and
compares the result with what the DP macros `globalFitL3Res.C` produced from the same
files, run under the same ROOT version (6.40): the covariance matrix, the parameters and
their errors, and for UL16 and UL18 `hjesfit` with its eigenvectors and components. They
agree exactly. It needs the golden files in `test/golden/`, which are not in git; see
`test/README.md`.

What was checked against the DP reference itself (2026-12-07):
* the four χ²/ndf of the table at the top, to all digits printed;
* the fits: bit-identical to the macros run under ROOT 6.40; against the outputs of the
  DP (ROOT 6.28) `hjesfit` differs by ≤ 1e-8 and the parameters by ≤ 4e-6, the
  difference of Minuit between the two ROOT versions;
* the figures: identical pixels (150 dpi) to the canvases of the macros run under
  6.40, and to the DP figures except for the anti-aliasing of the glyphs;
* the input creation: see `input/README.md`.

## Known limits

Listed in `toDo.txt`. The main ones:

* The input creation writes all its steps into one shared `jecdata<epoch>.root`, updated
  in place (`toDo.txt` F8).
* `jecMakeCard` supports the samples of the four epochs (multijet, inclusive jets, γ+jet,
  Z+jet, hadW, PF fractions), not dijets.
* Combined fits share the model parameters between epochs; the Run 2 combination of
  the DP is not ported.
* Of the plots of `globalFitL3Res.C` only the DP figures were ported. The fit writes no
  refitted FSR (`hkfsr2_*`) for the channels with α-extrapolated FSR (`toDo.txt` G1).
