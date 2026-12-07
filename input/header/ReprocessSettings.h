#pragma once
// The settings of Reprocess (input/config/Reprocess.json), parsed once and checked at
// start-up: every key, type and per-era value that the step needs (a "null" left by the
// era/epoch overrides is an error naming the epoch when it is needed). Paths are resolved
// with Inputs.
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "GraphTools.h"

class Inputs;

struct ReprocessSettings {
  // A rule of a rule list (ratioFromDataMc, cleaning.ptRanges): it matches a sample whose
  // name is in `samples` and a type in `types` (all types if absent).
  struct Rule {
    std::set<std::string> samples;
    std::optional<std::set<std::string>> types;
    std::string op;                      // ratioFromDataMc: "ratio" or "diff"
    double lo = 0;                       // ptRanges: [lo, hi]; hi absent = no limit
    std::optional<double> hi;
    bool matches(const std::string& sample, const std::string& type) const;
  };
  struct Product {
    std::set<std::string> tiers, types;
    std::set<int> etaBins;
    std::set<double> alphas;
  };
  struct Names {
    // Object names inside the input files; a missing entry (null in the configuration)
    // is an error when it is needed.
    std::map<std::string, std::string> multijet, hadw, gamjet, zll;
  };
  // A correction y -> y * f(ptFactor * pT) (op "multiply", the mass corrections),
  // y -> y * value (op "scale"), y -> y / f(pT) * scale (op "divide", the multijet recoil
  // scale) or y -> y / (1 + 0.01 f(pT)) (op "jerHybrid", the multijet JER-hybrid factor),
  // for the points of `sample` in `tiers` and `types` (all types if absent), except the
  // notRatioTypes of the ratio tier.
  struct Correction {
    std::string key, op;
    bool apply = false;
    std::string sample;
    std::set<std::string> tiers, notRatioTypes;
    std::optional<std::set<std::string>> types;
    std::string formula;
    std::vector<double> parameters;
    double xmin = 0, xmax = 0;
    double ptFactor = 1;
    double value = 1;  // scale: the factor; divide: the scale
    bool matches(const std::string& tier, const std::string& type, const std::string& sample) const;
  };
  struct Frame {
    int nbins;
    double xmin, xmax, minimum, maximum;
    std::string title;
  };
  struct Uncertainty {
    std::string file, source;
  };
  struct CombinedJec {
    std::vector<double> lumis;
    std::vector<std::string> corrector;
  };
  struct BandHistogram {
    std::string key, name, title;
    std::optional<std::pair<std::string, double>> fill;  // ROOT colour name and alpha
  };

  bool verbose;
  std::vector<std::string> tiers, types, samples;
  std::set<std::string> fractions, mpfComponents;
  std::vector<std::pair<double, double>> etaBins;
  std::vector<double> alphas;
  std::map<std::string, Product> products;
  std::map<std::string, std::string> inputs;  // input key -> resolved path (null entries left out)
  std::string zllDirectory, incjetEra;
  Names names;
  std::map<std::string, std::string> paths;
  std::map<std::string, int> countsRebinX;
  std::vector<Rule> ratioFromDataMc;
  graphTools::MergeWeights zllMergeWeights;
  std::optional<double> zllMergePtMin;
  bool writeOrig;
  double maxError, minEvents;
  std::set<std::string> minEventsSamples;
  std::vector<Rule> ptRanges;
  std::map<std::string, double> hadwRatioErrorScale;  // null entries are left out
  std::set<std::string> ratioErrorsFromDataMc;
  double multijetRatioWindow;
  std::vector<Correction> corrections;                                // in the order they are applied
  std::map<std::string, std::vector<std::pair<double, double>>> snipe;  // sample -> [centre, half width]
  std::map<std::string, std::map<std::string, int>> marker;           // ROOT constants resolved
  std::map<std::string, int> color;
  std::map<std::string, double> markerSize;                           // "0.10" -> size
  Frame frame;
  // jec
  std::string jecDirectory, jecAlgorithm, etaWeights, etaWeightsObject;
  int etaWeightsFirstBin;  // the lowest pT bin of the weights that is used (0: underflow)
  double jetArea;
  double rhoAverage;
  double inversionMin, inversionMax;
  std::string inversion;  // getx, memo or secant
  std::vector<double> ptBins;
  std::map<std::string, std::vector<std::string>> correctors;  // key -> [L1, L2, residual] tags
  std::vector<CombinedJec> combined, combinedDp;
  Uncertainty uncertaintyReference;
  std::string uncertaintyFile;
  std::map<std::string, std::string> uncertaintySources;
  std::vector<BandHistogram> histograms;

  // True if the input key is set for this epoch.
  bool hasInput(const std::string& key) const { return inputs.count(key) != 0; }
  // The path of an input; an error naming the epoch if it is not set.
  const std::string& input(const std::string& key) const;

  static ReprocessSettings parse(const nlohmann::json& json, const std::string& where, const Inputs& inputs);

 private:
  std::string where_;
};
