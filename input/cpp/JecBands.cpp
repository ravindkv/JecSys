#include "JecBands.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <set>
#include <vector>

#include "CondFormats/JetMETObjects/interface/FactorizedJetCorrector.h"
#include "CondFormats/JetMETObjects/interface/JetCorrectionUncertainty.h"
#include "InputStep.h"
#include "JecSysError.h"
#include "TDirectory.h"
#include "TH1D.h"
#include "TH2.h"
#include "TextTools.h"

// The correctors and uncertainty sources of one run.
struct JecBands::Correctors {
  std::map<std::string, FactorizedJetCorrector*> cor;                  // jec.correctors
  std::vector<std::pair<double, FactorizedJetCorrector*>> combined, dp;  // luminosity weight, corrector
  std::map<std::string, JetCorrectionUncertainty*> unc;                 // jec.uncertainty.sources
  JetCorrectionUncertainty* uncRef1 = nullptr;                          // jec.uncertainty.reference
  FactorizedJetCorrector& at(const std::string& key) const { return *cor.at(key); }
};

namespace {

std::vector<std::pair<double, FactorizedJetCorrector*>> weighted(
    const std::vector<ReprocessSettings::CombinedJec>& entries, CorrectorCache& cache, const std::string& where) {
  double lumtot = 0;
  for (const auto& entry : entries) {
    for (double lumi : entry.lumis) lumtot += lumi;
  }
  std::vector<std::pair<double, FactorizedJetCorrector*>> result;
  double weightSum = 0;
  for (const auto& entry : entries) {
    double group = 0;
    for (double lumi : entry.lumis) group += lumi;
    result.emplace_back(group / lumtot, &cache.corrector(entry.corrector));
    weightSum += group / lumtot;
  }
  if (!entries.empty() && std::fabs(weightSum - 1) >= 1e-4) throw JecSysError(where + ": weights do not add up to 1");
  return result;
}

}  // namespace

const std::set<std::string>& JecBands::knownKeys() {
  static const std::set<std::string> keys = {"herr",     "herr_l2l3res", "herr_dp", "herr_ref", "herr_spr",
                                             "herr_pu",  "herr_noflv",   "herr_mpf", "herr_pt", "hrun1",
                                             "hjes",     "hl1bias",      "hl2cos"};
  return keys;
}

JecBands::JecBands(const ReprocessSettings& settings, std::string corLevel, std::string epochName,
                   JecInverter::Mode mode)
    : cfg_(settings), corLevel_(std::move(corLevel)), epochName_(std::move(epochName)), mode_(mode) {
  for (const auto& spec : cfg_.histograms) {
    if (!knownKeys().count(spec.key)) {
      throw JecSysError("Reprocess.json (" + epochName_ + "): jec.histograms: unknown key '" + spec.key + "'");
    }
    if (spec.key == "herr_dp" && cfg_.combinedDp.empty()) {
      throw JecSysError("Reprocess.json (" + epochName_ + "): herr_dp needs jec.combinedDp");
    }
  }
}

void JecBands::make(TDirectory& out, TH2& h2) {
  if (cfg_.verbose) std::printf("Instantiating JECs...\n");
  CorrectorCache cache(cfg_.jecDirectory, cfg_.jecAlgorithm, cfg_.verbose);
  Correctors c;
  for (const auto& [key, tags] : cfg_.correctors) c.cor[key] = &cache.corrector(tags);
  const std::string where = "Reprocess.json (" + epochName_ + "): jec.";
  c.combined = weighted(cfg_.combined, cache, where + "combined");
  c.dp = weighted(cfg_.combinedDp, cache, where + "combinedDp");
  if (cfg_.verbose) std::printf("Loading uncertainty sources...\n");
  c.uncRef1 = &cache.uncertainty(cfg_.uncertaintyReference.file, cfg_.uncertaintyReference.source);
  for (const auto& [key, source] : cfg_.uncertaintySources) c.unc[key] = &cache.uncertainty(cfg_.uncertaintyFile, source);

  JecInverter getJec(cfg_.jetArea, cfg_.inversionMin, cfg_.inversionMax, mode_);
  const int npt = static_cast<int>(cfg_.ptBins.size()) - 1;

  for (const auto& [eta1, eta2] : cfg_.etaBins) {
    if (!out.cd("ratio")) throw JecSysError("reprocess: no ratio directory in the output");
    TDirectory* dout1 = out.GetDirectory("ratio");
    const std::string name1 =
        textTools::formatTemplate("eta{a:02.0f}-{b:02.0f}", {{"a", eta1 * 10.0}, {"b", eta2 * 10.0}});
    dout1->cd(name1.c_str());
    TDirectory* dout2 = dout1->GetDirectory(name1.c_str());
    dout2->cd();
    std::printf("Eta bin:%g-%g\n", eta1, eta2);
    std::fflush(stdout);
    // All belong to dout2.
    std::map<std::string, TH1D*> hists;
    for (const auto& spec : cfg_.histograms) {
      hists[spec.key] = new TH1D(spec.name.c_str(), spec.title.c_str(), npt, cfg_.ptBins.data());
    }
    for (int ipt = 1; ipt != npt + 1; ++ipt) {
      const double pt = 0.5 * (cfg_.ptBins[ipt - 1] + cfg_.ptBins[ipt]);  // TH1::GetBinCenter
      fillBin(hists, ipt, pt, eta1, eta2, h2, c, getJec);
    }

    dout2->cd();
    for (const auto& spec : cfg_.histograms) {
      TH1D* h = hists.at(spec.key);
      if (spec.fill) {
        h->SetMarkerSize(0);
        h->SetFillStyle(1001);
        h->SetFillColorAlpha(inputTools::rootConstant(spec.fill->first, "Reprocess.json"), spec.fill->second);
      }
      h->Write();
    }
  }
  if (cfg_.verbose) std::printf("JEC inversion: %s\n", getJec.statistics().c_str());
}

void JecBands::fillBin(std::map<std::string, TH1D*>& hists, int ipt, double pt, double eta1, double eta2, TH2& h2,
                       const Correctors& c, JecInverter& getJec) const {
  TAxis* xaxis = h2.GetXaxis();
  const int jpt = std::max(cfg_.etaWeightsFirstBin, std::min(xaxis->FindBin(pt), xaxis->GetNbins()));
  TH1D* heta = h2.ProjectionY(("heta_" + std::to_string(ipt)).c_str(), jpt, jpt);  // belongs to the output
  const int ieta2 = heta->FindBin(eta2), ieta1 = heta->FindBin(eta1);
  const int intw = static_cast<int>(heta->Integral(ieta1, ieta2 - 1));
  const int neta = 2 * (ieta2 - ieta1);
  if (!(eta2 > eta1 && eta1 >= 0)) throw JecSysError("reprocess: bad eta bin");
  const bool closure = corLevel_ == "L1L2L3Res";
  const double rho = cfg_.rhoAverage;

  // Weighted sums; L1 and L2 terms are w / correction.
  double sVal = 0, sL2l3res = 0, sDp = 0, sW = 0, sRun1 = 0, sJes = 0;
  double sL1flat = 0, sL1pt = 0, sL2c = 0, sL2s = 0;
  std::map<std::string, double> errSum;
  for (int jeta = 0; jeta != neta; ++jeta) {
    const int keta = ieta1 + (jeta % (neta / 2));
    const double eta = (jeta < neta / 2 ? -1 : 1) * heta->GetBinCenter(keta);
    const double w = intw ? heta->GetBinContent(keta) / (2 * intw) : 1.0 / neta;
    if (!(w <= 1)) throw JecSysError("reprocess: eta weight above 1 at pT " + textTools::formatDouble(pt));

    // luminosity-weighted JES of the epoch
    double val = 0;
    for (std::size_t k = 0; k != c.combined.size(); ++k) {
      const double term = c.combined[k].first * (1.0 / getJec(*c.combined[k].second, eta, pt, rho));
      val = k == 0 ? term : val + term;
    }
    double valdp = 0;
    for (std::size_t k = 0; k != c.dp.size(); ++k) {
      const double term = c.dp[k].first * (1.0 / getJec(*c.dp[k].second, eta, pt, rho));
      valdp = k == 0 ? term : valdp + term;
    }
    double jesrun1 = 1.0 / getJec(c.at("run1"), eta, pt, rho);
    double jes = 1.0 / getJec(c.at("old"), eta, pt, rho);
    const double vall2l3res = val;
    if (closure) {  // closure test: bands relative to the old JES
      val = val / jes;
      jesrun1 = jesrun1 / jes;
      jes = jes / jes;
    }
    sL2l3res += w * vall2l3res;
    sDp += w * valdp;
    sRun1 += w * jesrun1;
    sVal += w * val;
    sJes += w * jes;
    sW += w;
    sL1flat += w / getJec(c.at("l1flat"), eta, pt, rho);
    sL1pt += w / getJec(c.at("l1pt"), eta, pt, rho);
    sL2c += w / getJec(c.at("l2c"), eta, pt, rho);
    sL2s += w / getJec(c.at("l2s"), eta, pt, rho);

    const auto addErr = [&](const std::string& key, JetCorrectionUncertainty& source) {
      source.setJetEta(eta);
      source.setJetPt(pt);
      const double err = source.getUncertainty(true);
      errSum[key] += w * err * err;
    };
    for (const auto& [key, source] : c.unc) addErr(key, *source);
    addErr("ref1", *c.uncRef1);
  }

  const double sumw = sW;
  const double val = sVal / sumw;
  std::map<std::string, double> err;
  for (const auto& [key, value] : errSum) err[key] = std::sqrt(value / sumw);
  const auto set = [&](const char* key, double content, std::optional<double> error) {
    const auto it = hists.find(key);
    if (it == hists.end()) return;
    it->second->SetBinContent(ipt, content);
    if (error) it->second->SetBinError(ipt, *error);
  };
  const double vall2l3res = sL2l3res / sumw, valdp = sDp / sumw;
  set("herr", val, val * err["total"]);
  set("herr_l2l3res", vall2l3res, vall2l3res * err["ref"]);
  set("herr_dp", valdp, valdp * err["ref"]);
  set("herr_ref", val, val * err["ref"]);
  set("herr_spr", val, val * std::sqrt(err["hcal"] * err["hcal"] + err["ecal"] * err["ecal"]));
  set("herr_pu", 1, val * err["pu"]);
  set("herr_noflv", val, val * err["noflv"]);
  set("herr_mpf", val, val * err["pt"]);
  set("herr_pt", val, val * std::sqrt(err["pt"] * err["pt"] + err["pu"] * err["pu"]));
  const double run1 = sRun1 / sumw;
  set("hrun1", run1, run1 * err["ref1"]);
  set("hjes", sJes / sumw, std::nullopt);
  const double l1bias = (sL1pt / sumw) / (sL1flat / sumw);
  set("hl1bias", l1bias, 0.5 * std::fabs(1 - l1bias));
  set("hl2cos", (1.0 / (sL2c / sumw)) / (1.0 / (sL2s / sumw)), std::nullopt);
}
