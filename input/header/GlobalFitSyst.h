#pragma once
// GlobalFitSyst (was globalFitSyst.C of the DP-2021-033 parts): systematic shapes for the
// global fit, written into <etaDir>/sys/ of the pre-fit file (UPDATE): multijet JER, photon
// scale (Zee mass eigenvectors) and hadronic-W fitProb shapes.
// Settings: input/config/GlobalFitSyst.json; each block can be switched off.
#include <map>
#include <string>
#include <vector>

#include "InputStep.h"
#include "TdrStyle.h"

class GlobalFitSyst : public InputStep {
 public:
  struct Function {
    std::string formula;
    double xmin, xmax;
    std::vector<double> parameters;
  };
  struct MultijetJer {
    bool enabled;
    std::string mode, binning, clone, output;
    double ptMin, ptMax, scale;
    std::map<std::string, Function> functions;  // "leading", "recoil"
  };
  struct GamMass {
    bool enabled;
    std::string binning, formula, output;
    double xmin, xmax, ptFactor;
    std::vector<std::vector<double>> errorMatrix;
  };
  struct HadwFitProb {
    bool enabled;
    std::string binning;
    double scale;
    std::map<std::string, Function> functions;
    struct Output {
      std::string name, function, minus;  // minus: empty if none
    };
    std::vector<Output> outputs;
  };
  struct Settings {
    std::string etaDir, fsrDir, sysDir;
    MultijetJer multijetJer;
    GamMass gamMass;
    HadwFitProb hadwFitProb;

    static Settings parse(const nlohmann::json& json, const std::string& where);
  };

  explicit GlobalFitSyst(const Epoch& epoch);

  std::string name() const override { return "globalFitSyst"; }
  void run(const std::string& jecdataPath) override;

 private:
  Epoch epoch_;
  Settings settings_;
  TdrStyle style_;
};
