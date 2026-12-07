#pragma once
// MakeCard: builds the datacard and the fit-ready shapes file of one epoch from the
// pre-fit file (was the first half of globalFitL3Res.C: choose samples, load graphs,
// apply the FSR correction, build the nuisance sources). Everything it needs to know
// comes from config/MakeCard.json and config/Inputs.json.
//
// The FSR correction of a sample is one of (DP-2021-033 used both, per sample):
//   alpha  R -> R / (1 + alpha_eff * k_FSR(pT)), k_FSR = fsr/hkfsr_* from SoftRadAlpha,
//          alpha_eff = min(max(alphaRef, ptReco / pT), alphaEffMax); its eigenvector
//          nuisances are scaled by alpha_eff at the bin centre;
//   hdm    R -> R + dR(pT), dR = fsr/hkfsr3_* from SoftRad (additive);
//   none   no correction; its FSR nuisances are kept as inactive parameters.
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ChannelKind.h"
#include "ConfigFile.h"
#include "Datacard.h"
#include "Inputs.h"

enum class FsrMethod { Alpha, Hdm, None };

struct SampleSettings {
  ChannelKind kind = ChannelKind::Response;
  int alpha = 30;                              // number in the graph name "<method>_<sample>_a<alpha>"
  FsrMethod fsr = FsrMethod::None;
  double ptReco = 0;                           // alpha FSR: alpha_eff >= ptReco / pT
  std::map<std::string, std::string> crecoil;  // multijet only: per method, graph of the recoil pT fraction
  std::optional<double> scale;                 // flat scale nuisance on every method of the sample (needs ptchs)
  std::optional<double> mpfScale;              // flat scale nuisance on MPF, or on every method (needs mpfchs1)
  std::string refIovJes;                       // multiply the data by this histogram of the reference IOV's fit
};

struct FsrSettings {
  int nEigenvectors = 2;      // FSR nuisances per channel (missing eigenvectors stay inactive)
  double alphaRef = 0.3;      // alpha FSR: reference alpha
  double alphaEffMax = 0.45;  // alpha FSR: upper limit of alpha_eff
  std::string alphaCorrection, alphaEigenvector;  // object names ({method}, {sample}, {index})
  std::string hdmCorrection, hdmEigenvector;      // object names ({method}, {sample}, {eigenvector})
  std::vector<std::string> hdmEigenvectors;       // eigenvector names of the HDM corrections
};

struct ExtraSource {
  enum class From { Epoch, RefIov, RefIovFit };
  std::string name;                    // may contain {index}: one source per index while the object exists
  std::string object;                  // path below ratio/<etaBin>/; may contain {index}
  From from = From::Epoch;             // pre-fit file of the epoch or of the reference IOV, or the fit result of the reference IOV
  std::vector<std::string> appliesTo;  // channel names
  // Optional: the shape is 1 - f(bin centre) on the binning of `object` (TFormula `formula`).
  std::string oneMinusFormula;
  std::vector<double> formulaParameters;
};

struct PfSample {
  std::string sample;
  int alpha = 30;
  double delta = 0;                   // dead zone, in %
  std::pair<double, double> ptRange;  // open interval
};

struct MakeCardConfig {
  std::pair<double, double> etaRange{0, 1.3};
  double ptMin = 15;
  std::vector<std::string> methods;
  std::vector<std::string> samples;
  std::map<std::string, SampleSettings> sampleSettings;
  FsrSettings fsr;
  bool mpfScaleOnAllMethods = false;
  std::vector<ExtraSource> sources;  // in nuisance order
  std::vector<std::string> pfFractions;
  std::vector<PfSample> pfSamples;
  std::string jesRef;

  static MakeCardConfig fromJson(const nlohmann::json& settings, const std::string& where);
};

class MakeCard {
 public:
  MakeCard(MakeCardConfig config, const Inputs& inputs, std::string resolvedConfigText);

  // Writes input/forfit/card/<corLevel>/<epoch>/{datacard.txt, shapes.root}. Returns the card.
  // Throws JecSysError if an input is missing; existing outputs are then left untouched.
  Datacard run(const Epoch& epoch) const;

 private:
  const MakeCardConfig config_;
  const Inputs& inputs_;
  const std::string resolvedConfigText_;
};
