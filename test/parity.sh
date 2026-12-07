#!/bin/bash
# Parity test of the fit: the chain (card -> workspace -> fit, runFit) must reproduce the
# fits of globalFitL3Res.C of the DP-2021-033 parts, run under ROOT 6.40 on the golden
# pre-fit files test/golden/<epoch>/jecdata<epoch>.root. See test/README.md.
#
# Compared (relative tolerance 1e-9; today the agreement is exact) with what the macro
# wrote: UL16 and UL18, every object of ratio/eta00-13/sys/ of the macro's jecdata file
# (covariance, parameters and errors, hjesfit with its eigenvectors and components, ...);
# UL17, the objects of its globalFitL3Res_emat.root (covariance, parameters and errors).
# The UL17 macro wrote no hjesfit* and eigen decomposition, so those are not compared.
cd "$(dirname "$0")/.." || exit 1
epochs="2016BCDEF 2016GH 2017BCDEF 2018ABCD"
for e in $epochs; do
  for f in jecdata$e.root globalFitL3Res_emat.root; do
    if [ ! -f "test/golden/$e/$f" ]; then
      echo "parity: SKIPPED, test/golden/$e/$f is missing (see test/README.md)"
      exit 0
    fi
  done
done
mkdir -p obj/test
./runFit -e all --inputs test/Inputs.golden.json > obj/test/parity.log 2>&1 || {
  echo "parity: runFit FAILED, see obj/test/parity.log"; tail -5 obj/test/parity.log; exit 1; }
status=0
compare() {  # <epoch> <corLevel> <golden file> <golden dir> [jecCompare options]
  local e=$1 level=$2 file=$3 dir=$4
  shift 4
  echo "== parity $e"
  ./jecCompare "obj/test/postfit/$level/$e/fit.root" ratio/eta00-13/sys "test/golden/$e/$file" "$dir" \
               --tolerance 1e-9 "$@" || status=1
}
compare 2016BCDEF L1L2L3Res jecdata2016BCDEF.root ratio/eta00-13/sys
compare 2016GH    L1L2L3Res jecdata2016GH.root    ratio/eta00-13/sys
compare 2017BCDEF L1L2Res   globalFitL3Res_emat.root / --allowMissing 'hjesfit.*|eigvec|eigmat'
compare 2018ABCD  L1L2Res   jecdata2018ABCD.root  ratio/eta00-13/sys
[ $status -eq 0 ] && echo "parity: OK" || echo "parity: FAILED"
exit $status
