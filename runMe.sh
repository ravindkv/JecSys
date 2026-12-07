# Full chain for the four DP-2021-033 epochs (2016BCDEF, 2016GH, 2017BCDEF, 2018ABCD).
# Use: source runMe.sh
#
# 1. Input creation: the inputs of ../jecsysdp2021033 -> input/forfit/reprocess/jecdata<epoch>.root
#    (input/jecMakeInputs, built and run by input/Makefile for the four epochs).
# 2. Global fit: datacard (input/forfit/card/) -> workspace -> fit -> plots and DP figure
#    (output/postfit/<corLevel>/<epoch>/), for every epoch, reference IOVs first.
make -C input && make && ./runFit -e all
