# Tests of the input creation

`make -C input test` runs

1. the unit tests `input/test/test*.cpp` (no input files needed): `GraphTools`, and the
   settings of every `input/config/*.json` for every epoch; and
2. the regression test `input/test/parity.sh`: the chain, run for the four epochs in one
   `jecMakeInputs` process, must reproduce the golden snapshots byte for byte, every
   object and every key cycle (`jecCompare --bytes --complete`). `INVERSION=getx` runs
   it with the reference JEC inversion instead of the default `memo`.

## Golden snapshots

`input/test/golden/<epoch>/<tag>.root` is the pre-fit file of the epoch after each step
of the chain (`input/config/InputChain.json`), for 2016BCDEF, 2016GH, 2017BCDEF and
2018ABCD:

| file | after | epochs |
|---|---|---|
| `1_reprocess.root` | reprocess (`reprocess.C`) | all |
| `2_softrad.root` | softRadAlpha, FSR from the α dependence (`softrad.C`) | all |
| `3_softrad3_13.root` | softRad, FSR with HDM, \|η\| < 1.3 (`softrad3.C`) | UL16 |
| `5_globalFitSyst.root` | globalFitSyst (`globalFitSyst.C`); the final file | all |

The tags are those of the per-step snapshots of the DP-2021-033 chain (`mk_reprocess.C`
of each part of `../jecsysdp2021033`); `4_softrad3_25` is not made (it only feeds a
sample that is not ported). The goldens were made by this chain on 2026-12-07, after it
had been checked against those DP snapshots (below). They are not in git (12 MB): keep a
copy. `GOLDEN_INPUTS=<dir>` points the test to another copy.

When the output is changed on purpose, make new goldens and say so in the commit:

```bash
input/jecMakeInputs -e all --outdir /tmp/jecdata --snapshot input/test/golden
```

## Check against DP-2021-033 (2026-12-07)

The DP chain of each part was run with its own macros under LCG_104 (ROOT 6.28), with a
copy of `jecdata<epoch>.root` after every step, and compared with our snapshots
(`jecCompare`, every object we write; the objects of the DP that are not ported are
listed in the `_doc` of each `input/config/*.json`):

| step | largest relative difference |
|---|---|
| reprocess | ≤ 4e-13 (2018ABCD: 0) |
| softRadAlpha | ≤ 3e-3 (UL17 eigenvector shifts; UL16 ≤ 1.5e-4, UL18 ≤ 3.4e-4) |
| softRad (UL16, HDM) | 0 |
| globalFitSyst (`sys/`) | 0 |

The softRadAlpha differences are those of Minuit between ROOT 6.28 and 6.40: its error
estimates differ at the 1e-8 level, and the eigenvector shifts amplify that. Run under
6.40, the macros give exactly our output. Note that ROOT 6.40 uses Minuit2 by default;
`SoftRadAlpha` sets TMinuit, as the macros had under 6.28.

The 6.28 snapshots after the first softrad step cannot be read completely under 6.40: the
graphs read back as empty, unnamed objects ("Could not find the StreamerInfo for version
4 of the class TGraph"), unless a file of an earlier step was opened first in the same
process. Their data are intact; compare only the objects the step writes, or open the
earlier snapshot first.
