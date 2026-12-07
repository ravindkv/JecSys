#pragma once
// Part 2 of Reprocess: the JEC reference bands of every eta bin, written to
// ratio/eta<..>/ (the histograms of jec.histograms: herr*, hrun1, hjes, hl1bias, hl2cos).
// Each pT bin averages the corrections over the eta bins of [eta1, eta2] (both signs),
// weighted with the jet eta distribution at that pT; a correction at a corrected pT comes
// from the JecInverter (getx, memo or secant, see JecInverter.h).
//
// The JES of the epoch is the luminosity-weighted average of the jec.combined residuals
// (herr_l2l3res; herr_dp from jec.combinedDp). At corLevel L1L2L3Res (closure inputs) the
// bands are relative to the old JES (jec.correctors.old), as reprocess.C of UL16.
#include <map>
#include <set>
#include <string>

#include "JecInverter.h"
#include "ReprocessSettings.h"

class TDirectory;
class TH1D;
class TH2;

class JecBands {
 public:
  JecBands(const ReprocessSettings& settings, std::string corLevel, std::string epochName, JecInverter::Mode mode);

  // `h2`: the pT-eta weights. Writes into out/ratio/eta<..>/.
  void make(TDirectory& out, TH2& h2);

  // The keys of jec.histograms this class can fill.
  static const std::set<std::string>& knownKeys();

 private:
  struct Correctors;
  void fillBin(std::map<std::string, TH1D*>& hists, int ipt, double pt, double eta1, double eta2, TH2& h2,
               const Correctors& cor, JecInverter& getJec) const;

  const ReprocessSettings& cfg_;
  std::string corLevel_, epochName_;
  JecInverter::Mode mode_;
};
