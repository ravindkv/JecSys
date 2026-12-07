#pragma once
// SoftRadAlpha (was softrad.C of DP-2021-033): the FSR correction k_FSR = dR/dalpha from
// the alpha dependence of the responses, for |eta| < 1.3. For every tier (data, mc, ratio),
// method (MPF, pT balance) and sample it
//   1. collects the responses of the alpha bins in pT bins of the sample's binning
//      (dropping points with no value or error, or above the binning, and points whose
//      error is less than half that of the previous alpha);
//   2. fits R(alpha) = R0 + k alpha in each pT bin (from alpha_min = ptRecoil / pT, with a
//      prior on the slope below 60 GeV), at the mean pT of the bin (pooled over every tier,
//      method, sample and alpha that shares the binning);
//   3. fits k(pT) with a smooth function and writes it, its fit uncertainty and the shifts
//      along the eigenvectors of its covariance matrix into the pre-fit file (UPDATE):
//        <tier>/eta00-13/fsr/hkfsr_<method>_<sample>[_eig<i>]
// The fits use TMinuit (Migrad), as the macro, whatever ROOT's default minimizer is.
// Settings: input/config/SoftRadAlpha.json.
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "InputStep.h"

class SoftRadAlpha : public InputStep {
 public:
  struct Prior {
    double y, error;
  };
  struct Fit {
    std::string formula;
    double xmin, xmax;
  };
  struct Sample {
    std::vector<int> alphas;                 // 100*alpha, in the order they are read
    std::string binning;                     // key of `binnings`; samples with the same binning pool their mean pT
    std::optional<double> ptRecoil;          // alpha_min = ptRecoil / pT ...
    double minAlpha = 0;                     // ... or this value
    std::string priors;                      // key of `priors`, empty: none
    std::string kfsrFit;                     // key of `kfsrFits`
    std::optional<double> fillEmptyBelow;    // fill empty bins below this pT from the k(pT) fit
  };
  struct Settings {
    std::string etaBin;
    std::vector<std::string> tiers, methods, samples;
    std::map<std::string, std::vector<double>> binnings;
    std::map<std::string, Sample> sampleSettings;
    Fit alphaFit;
    std::vector<double> alphaFitStart;
    double alphaFitMax;
    double errorDropFactor;
    double priorPtMax, priorAlpha;
    std::map<std::string, std::map<std::string, std::map<std::string, Prior>>> priors;  // set -> method -> tier
    std::map<std::string, std::map<std::string, Fit>> kfsrFits;                          // set -> method
    std::string inputName, fsrDirName, kfsrName, eigName;

    static Settings parse(const nlohmann::json& json, const std::string& where);
  };

  SoftRadAlpha(const Epoch& epoch, bool verbose);

  std::string name() const override { return "softRadAlpha"; }
  void run(const std::string& jecdataPath) override;

 private:
  Epoch epoch_;
  bool verbose_;
  Settings settings_;
};
