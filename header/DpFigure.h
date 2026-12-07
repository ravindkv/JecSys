#pragma once
// DpFigure: the global-fit figures of CMS-DP-2021/033, as drawn by globalFitL3Res.C:
//   shifted        (c1, globalFitL3res_shifted.pdf; the DP figure of UL17 and UL18)
//   doublyShifted  (c1d, globalFitL3res_doublyshifted.pdf; the DP figure of UL16)
// Settings come from config/DpFigure.json. Inputs: fit.root of the epoch (fitted
// parameters, covariance, chi2), the workspace it was fitted from (data, nuisance shapes,
// model, closure reference), the pre-fit file of the epoch (JES bands, inclusive jets) and,
// for an epoch that is not a reference IOV, the fit.root of its reference IOV.
//
// The post-fit points are those of the macro: data + sum of the fitted nuisance shifts
// for the points in the fit (multijet: data times the model at the recoil pT); points
// below the fit's ptMin keep their pre-fit value (multijet: times the JES band at the
// recoil pT). Their error bars are the pre-fit uncertainties.
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "Inputs.h"

struct DpSampleStyle {
  std::optional<double> markerSize;
  std::optional<int> lineWidth;
  std::optional<int> color;
};

struct DpFigureConfig {
  std::vector<std::string> figures;  // "shifted", "doublyShifted"
  std::string tdrStyle;              // path of TdrStyle.json
  std::string cmsText, extraText, energyText, lumiText;
  std::string xTitle, yTitle;
  std::pair<double, double> ptRange, yRange, doublyShiftedYRange;
  std::string selectionText, ptBalanceHeader, mpfHeader;
  std::map<std::string, std::string> sampleLabels;
  std::map<std::string, DpSampleStyle> sampleStyles;
  std::string jesBand, systematicBand, systematicLabel, newJesBand;
  int systematicFillColor = 0;
  bool incJetEnabled = false, incJetInShifted = false, incJetInDoublyShifted = false;
  std::string incJetGraph, incJetLabel, incJetJesOfRefIov, incJetJesOfRefIovFit;
  double ptBalanceShift = 1, maxUncertainty = 0;
  double multijetDownPtMax = 0, multijetDownMarkerSize = 0;
  std::map<std::string, int> multijetDownMarkers;  // per method
  int multijetDownColor = 0;
  bool unityLine = false;

  static DpFigureConfig fromJson(const nlohmann::json& settings, const std::string& where);
};

class DpFigure {
 public:
  DpFigure(DpFigureConfig config, const Inputs& inputs);

  // Draws the figures of `epoch` from `fitFile`; writes <outDir>/globalFitL3res_<figure>.pdf.
  // Returns the paths written.
  std::vector<std::string> run(const Epoch& epoch, const std::string& fitFile, const std::string& outDir) const;

 private:
  const DpFigureConfig config_;
  const Inputs& inputs_;
};
