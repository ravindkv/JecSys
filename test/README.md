# Tests

`make test` runs

1. the unit tests `test/test*.cpp` (no input files needed), and
2. the parity test `test/parity.sh`: the fit chain (`runFit -e all`) must reproduce the
   fits of the DP-2021-033 macros `globalFitL3Res.C` for the four epochs.

## Golden files for the parity test

```
test/golden/<epoch>/jecdata<epoch>.root          the pre-fit file the macro fitted, with what it wrote into it
test/golden/<epoch>/globalFitL3Res_emat.root     the covariance matrix and parameters the macro wrote
```

for 2016BCDEF, 2016GH, 2017BCDEF and 2018ABCD. They are not in git (`*.root` is ignored).
If they are missing the parity test is skipped with a message.

`test/Inputs.golden.json` is `config/Inputs.json` with the pre-fit files pointed to the
goldens and the outputs to `obj/test/`. The test fits the pre-fit graphs of the goldens
and compares (`jecCompare`, relative tolerance 1e-9; the agreement is exact) with what the
macro wrote:

| epoch | golden | compared |
|---|---|---|
| 2016BCDEF, 2016GH, 2018ABCD | `jecdata<epoch>.root`, `ratio/eta00-13/sys/` | every object the macro wrote there: `emat`, `vpar`, `verr`, `hjesfit*`, `eigvec`, `eigmat`, ... |
| 2017BCDEF | `globalFitL3Res_emat.root` | `emat`, `vpar`, ... (the UL17 macro wrote no `hjesfit` and no eigen decomposition) |

## How they were made (2026-12-07)

The goldens are the outputs of the macros of the UL16, UL17 and UL18 parts of
`../jecsysdp2021033`, run under the system ROOT 6.40 (the version JecSys builds with)
on the pre-fit files of the JecSys input creation of that day (their pre-fit graphs are
those `make inputs` writes). Under 6.40 the macros give the same fit as the DP
(ROOT 6.28) to the precision of Minuit (`hjesfit` ≤ 1e-8, parameters ≤ 4e-6), and our
fit is bit-identical to them, so the test can be exact.

To make them again, in a scratch copy of each part of `../jecsysdp2021033`:
* copy `input/forfit/reprocess/jecdata<epoch>.root` to the part's `rootfiles/` under the
  name its `globalFitL3Res.C` reads (UL17: `jecdataBCDEF.root`);
* the UL16 macro needs `std::string CorLevel = "L1L2L3Res";` defined in a separately
  ACLiC-loaded file (it is an `extern` of `reprocess.C`), and 2016GH needs the 2016BCDEF
  fit first (it reads `sys/hjesfit` of `jecdata2016BCDEF.root`);
* run `globalFitL3Res.C` for the epoch with the samples and methods of the DP,
  `globalFitL3Res(0.0,1.3,"<epoch>","<samples>","PtBalMPF")` with the samples
  `MJDJ_gam_zll_hadw` (2016BCDEF, 2018ABCD), `MJDJ_inc_gam_zll_hadw` (2016GH),
  `MJDJ_gam_zll` (UL17, epoch `BCDEF`), and copy the updated
  `jecdata<epoch>.root` and `globalFitL3Res_emat.root` (UL16:
  `globalFitL3Res_emat_<epoch>.root`) to `test/golden/<epoch>/` under the names above.

When the numbers are changed on purpose (a `toDo.txt` item), the macros are no longer
the reference. Then make new golden files from the chain itself and say so in the commit.
