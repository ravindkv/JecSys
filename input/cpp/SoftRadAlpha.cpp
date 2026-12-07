#include "SoftRadAlpha.h"

#include <cmath>
#include <cstdio>
#include <memory>

#include "JecSysError.h"
#include "Math/MinimizerOptions.h"
#include "TF1.h"
#include "TFile.h"
#include "TGraphErrors.h"
#include "TH1D.h"
#include "TMatrixD.h"
#include "TMinuit.h"
#include "TProfile.h"
#include "TROOT.h"
#include "TVectorD.h"
#include "TextTools.h"

namespace {

using textTools::formatTemplate;

const char* kClass = "SoftRadAlpha";

SoftRadAlpha::Fit parseFit(const nlohmann::json& json, const std::string& where) {
  // [formula, xmin, xmax]
  if (!json.is_array() || json.size() != 3 || !json[0].is_string() || !json[1].is_number() || !json[2].is_number()) {
    throw JecSysError(where + ": expected [formula, xmin, xmax]");
  }
  return {json[0].get<std::string>(), json[1].get<double>(), json[2].get<double>()};
}

// The fits of the macro: TGraph::Fit with TMinuit (Migrad). ROOT 6.32+ defaults to Minuit2,
// which converges to slightly different values; the previous default is restored on exit.
class MinuitScope {
 public:
  MinuitScope()
      : type_(ROOT::Math::MinimizerOptions::DefaultMinimizerType()),
        algo_(ROOT::Math::MinimizerOptions::DefaultMinimizerAlgo()) {
    ROOT::Math::MinimizerOptions::SetDefaultMinimizer("Minuit", "Migrad");
  }
  ~MinuitScope() { ROOT::Math::MinimizerOptions::SetDefaultMinimizer(type_.c_str(), algo_.c_str()); }
  MinuitScope(const MinuitScope&) = delete;
  MinuitScope& operator=(const MinuitScope&) = delete;

 private:
  std::string type_, algo_;
};

// sr_fitError of the macro: the fit uncertainty of f at x, from the covariance matrix and
// numerical derivatives (steps of 0.1 sigma of each parameter).
double fitError(TF1& f, const TMatrixD& emat, double x) {
  const int n = f.GetNpar();
  std::vector<double> df(n);
  for (int i = 0; i != n; ++i) {
    const double p = f.GetParameter(i);
    const double dp = 0.1 * f.GetParError(i);
    f.SetParameter(i, p + dp);
    const double fup = f.Eval(x);
    f.SetParameter(i, p - dp);
    const double fdw = f.Eval(x);
    f.SetParameter(i, p);
    df[i] = (dp ? (fup - fdw) / (2. * dp) : 0);
  }
  double sumerr2 = 0;
  for (int i = 0; i != n; ++i) {
    for (int j = 0; j != n; ++j) sumerr2 += emat[i][j] * df[i] * df[j];
  }
  return std::sqrt(sumerr2);
}

}  // namespace

SoftRadAlpha::Settings SoftRadAlpha::Settings::parse(const nlohmann::json& json, const std::string& where) {
  const SettingsReader r(json, where,
                         {"etaBin", "tiers", "methods", "samples", "binnings", "sampleSettings", "alphaFit",
                          "errorDropFactor", "priors", "kfsrFits", "names"});
  Settings s;
  s.etaBin = r.get<std::string>("etaBin");
  s.tiers = r.get<std::vector<std::string>>("tiers");
  s.methods = r.get<std::vector<std::string>>("methods");
  s.samples = r.get<std::vector<std::string>>("samples");
  s.binnings = r.get<std::map<std::string, std::vector<double>>>("binnings");
  for (const auto& [key, edges] : s.binnings) {
    if (edges.size() < 2) throw JecSysError(where + ".binnings." + key + ": needs at least two edges");
  }

  const SettingsReader alphaFit = r.child("alphaFit", {"formula", "range", "start", "xmax"});
  const auto [fmin, fmax] = alphaFit.range("range");
  s.alphaFit = {alphaFit.get<std::string>("formula"), fmin, fmax};
  s.alphaFitStart = alphaFit.get<std::vector<double>>("start");
  s.alphaFitMax = alphaFit.get<double>("xmax");
  s.errorDropFactor = r.get<double>("errorDropFactor");

  const nlohmann::json priors = r.get<nlohmann::json>("priors");
  if (!priors.is_object()) throw JecSysError(where + ".priors: expected a JSON object");
  for (auto set = priors.begin(); set != priors.end(); ++set) {
    if (set.key() == "ptMax" || set.key() == "alpha") continue;
    if (!set.key().empty() && set.key()[0] == '_') continue;
    for (auto method = set.value().begin(); method != set.value().end(); ++method) {
      for (auto tier = method.value().begin(); tier != method.value().end(); ++tier) {
        const auto pair = tier.value().get<std::vector<double>>();
        if (pair.size() != 2) {
          throw JecSysError(where + ".priors." + set.key() + "." + method.key() + "." + tier.key() + ": [y, error]");
        }
        s.priors[set.key()][method.key()][tier.key()] = {pair[0], pair[1]};
      }
    }
  }
  if (!priors.contains("ptMax") || !priors.contains("alpha")) throw JecSysError(where + ".priors: needs ptMax and alpha");
  s.priorPtMax = priors.at("ptMax").get<double>();
  s.priorAlpha = priors.at("alpha").get<double>();

  const nlohmann::json fits = r.get<nlohmann::json>("kfsrFits");
  for (auto set = fits.begin(); set != fits.end(); ++set) {
    if (!set.key().empty() && set.key()[0] == '_') continue;
    for (auto method = set.value().begin(); method != set.value().end(); ++method) {
      s.kfsrFits[set.key()][method.key()] =
          parseFit(method.value(), where + ".kfsrFits." + set.key() + "." + method.key());
    }
  }

  const SettingsReader samples = r.child("sampleSettings", {s.samples.begin(), s.samples.end()});
  for (const std::string& name : s.samples) {
    const SettingsReader e =
        samples.child(name, {"alphas", "binning", "ptRecoil", "minAlpha", "priors", "kfsrFit", "fillEmptyBelow"});
    Sample sample;
    sample.alphas = e.get<std::vector<int>>("alphas");
    sample.binning = e.get<std::string>("binning");
    if (!s.binnings.count(sample.binning)) throw JecSysError(e.where() + ": unknown binning " + sample.binning);
    // null (or absent: a null override deletes the key) = not set
    const auto set = [&](const char* key) { return e.has(key) && !e.json().at(key).is_null(); };
    if (set("ptRecoil")) sample.ptRecoil = e.get<double>("ptRecoil");
    if (set("minAlpha")) sample.minAlpha = e.get<double>("minAlpha");
    if (sample.ptRecoil.has_value() == set("minAlpha")) {
      throw JecSysError(e.where() + ": set exactly one of ptRecoil and minAlpha");
    }
    if (set("priors")) {
      sample.priors = e.get<std::string>("priors");
      if (!s.priors.count(sample.priors)) throw JecSysError(e.where() + ": unknown priors " + sample.priors);
    }
    sample.kfsrFit = e.get<std::string>("kfsrFit");
    if (!s.kfsrFits.count(sample.kfsrFit)) throw JecSysError(e.where() + ": unknown kfsrFit " + sample.kfsrFit);
    for (const std::string& method : s.methods) {
      if (!s.kfsrFits.at(sample.kfsrFit).count(method)) {
        throw JecSysError(e.where() + ": kfsrFits." + sample.kfsrFit + " has no " + method);
      }
    }
    if (set("fillEmptyBelow")) sample.fillEmptyBelow = e.get<double>("fillEmptyBelow");
    s.sampleSettings[name] = sample;
  }

  const SettingsReader names = r.child("names", {"input", "fsrDir", "kfsr", "eig"});
  s.inputName = names.get<std::string>("input");
  s.fsrDirName = names.get<std::string>("fsrDir");
  s.kfsrName = names.get<std::string>("kfsr");
  s.eigName = names.get<std::string>("eig");
  return s;
}

SoftRadAlpha::SoftRadAlpha(const Epoch& epoch, bool verbose)
    : epoch_(epoch),
      verbose_(verbose),
      settings_(Settings::parse(inputTools::loadSettings(kClass, epoch), inputTools::settingsWhere(kClass, epoch))) {}

void SoftRadAlpha::run(const std::string& path) {
  const Settings& cfg = settings_;
  const std::string where = inputTools::settingsWhere(kClass, epoch_);
  inputTools::requireFile(path, name());
  const MinuitScope minuit;
  gROOT->cd();
  std::unique_ptr<TFile> fin = inputTools::openFile(path, "UPDATE");
  gROOT->cd();

  // The pT binnings (for FindBin) and the mean pT of their bins, pooled over every tier,
  // method, sample and alpha that uses the binning (the order of the fills is the macro's).
  std::map<std::string, std::unique_ptr<TH1D>> hpt;
  std::map<std::string, std::unique_ptr<TProfile>> ppt;
  for (const auto& [key, edges] : cfg.binnings) {
    const int n = static_cast<int>(edges.size()) - 1;
    hpt[key] = std::make_unique<TH1D>(("hpt_" + key).c_str(), "", n, edges.data());
    hpt[key]->SetDirectory(nullptr);
    ppt[key] = std::make_unique<TProfile>(("ppt_" + key).c_str(), "", n, edges.data());
    ppt[key]->SetDirectory(nullptr);
  }

  // 1. responses vs alpha in each pT bin: gamap[tier][method][sample][pT bin low edge]
  using Graphs = std::map<int, std::unique_ptr<TGraphErrors>>;
  std::map<std::string, std::map<std::string, std::map<std::string, Graphs>>> gamap;
  for (const std::string& d : cfg.tiers) {
    for (const std::string& m : cfg.methods) {
      for (const std::string& s : cfg.samples) {
        const Sample& sample = cfg.sampleSettings.at(s);
        TH1D& h = *hpt.at(sample.binning);
        TProfile& p = *ppt.at(sample.binning);
        const double ptmax = cfg.binnings.at(sample.binning).back();
        Graphs& gam = gamap[d][m][s];
        for (int a : sample.alphas) {
          const std::string name = formatTemplate(
              cfg.inputName, {{"dir", d}, {"eta", cfg.etaBin}, {"method", m}, {"sample", s}, {"alpha", a}});
          std::unique_ptr<TGraphErrors> g(inputTools::get<TGraphErrors>(*fin, name, path));
          for (int i = g->GetN() - 1; i != -1; --i) {
            if (g->GetY()[i] == 0 || g->GetEY()[i] == 0 || g->GetX()[i] > ptmax) g->RemovePoint(i);
          }
          for (int i = 0; i != g->GetN(); ++i) {
            const double pt = g->GetX()[i];
            p.Fill(pt, pt);
            const int ipt = int(h.GetBinLowEdge(h.FindBin(pt)) + 0.5);
            std::unique_ptr<TGraphErrors>& ga = gam[ipt];
            if (!ga) ga = std::make_unique<TGraphErrors>(0);
            const int n = ga->GetN();
            ga->SetPoint(n, 0.01 * a, g->GetY()[i]);
            ga->SetPointError(n, 0, g->GetEY()[i]);
          }
        }
        for (auto& [ipt, ga] : gam) {
          for (int i = ga->GetN() - 1; i != -1; --i) {
            if (i > 0 && ga->GetX()[i] != ga->GetX()[i - 1] &&
                ga->GetEY()[i] < cfg.errorDropFactor * ga->GetEY()[i - 1]) {
              if (verbose_) {
                std::printf("softRadAlpha %s %s %s pT %d: alpha %g dropped (error %g < %g * %g)\n", d.c_str(),
                            m.c_str(), s.c_str(), ipt, ga->GetX()[i], ga->GetEY()[i], cfg.errorDropFactor,
                            ga->GetEY()[i - 1]);
              }
              ga->RemovePoint(i);
            }
          }
        }
      }
    }
  }

  // 2. the slope k = dR/dalpha in each pT bin: gkmap[tier][method][sample], vs mean pT
  std::map<std::string, std::map<std::string, std::map<std::string, std::unique_ptr<TGraphErrors>>>> gkmap;
  for (const std::string& d : cfg.tiers) {
    for (const std::string& m : cfg.methods) {
      for (const std::string& s : cfg.samples) {
        const Sample& sample = cfg.sampleSettings.at(s);
        TProfile& p = *ppt.at(sample.binning);
        for (auto& [ipt, ga] : gamap[d][m][s]) {
          const std::string fname = "f1_" + d + "_" + m + "_" + s + "_" + std::to_string(ipt);
          std::unique_ptr<TF1> f1 =
              inputTools::makeFunction(fname, cfg.alphaFit.formula, cfg.alphaFit.xmin, cfg.alphaFit.xmax, where);
          f1->SetParameters(cfg.alphaFitStart.data());
          const double minalpha = sample.ptRecoil ? *sample.ptRecoil / ipt : sample.minAlpha;
          if (ipt < cfg.priorPtMax && !sample.priors.empty()) {
            const auto& set = cfg.priors.at(sample.priors);
            if (set.count(m) && set.at(m).count(d)) {
              const Prior& prior = set.at(m).at(d);
              const int n = ga->GetN();
              ga->SetPoint(n, cfg.priorAlpha, prior.y);
              ga->SetPointError(n, 0, prior.error);
            }
          }
          std::unique_ptr<TGraphErrors>& gk = gkmap[d][m][s];
          if (!gk) gk = std::make_unique<TGraphErrors>(0);
          if (ga->GetN() > 2) {
            f1->SetRange(minalpha, cfg.alphaFitMax);
            ga->Fit(f1.get(), "QRN");
            if (f1->GetNDF() >= 0) {
              const double pt = p.GetBinContent(p.FindBin(ipt));
              const int n = gk->GetN();
              gk->SetPoint(n, pt, f1->GetParameter(1));
              gk->SetPointError(n, 0, f1->GetParError(1));
            } else if (verbose_) {
              std::printf("softRadAlpha: NDF < 0 in %s %s %s pT %d\n", d.c_str(), s.c_str(), m.c_str(), ipt);
            }
          } else if (verbose_) {
            std::printf("softRadAlpha: <= 2 points in %s %s %s pT %d\n", d.c_str(), s.c_str(), m.c_str(), ipt);
          }
        }
      }
    }
  }

  // 3. k(pT): fit, uncertainty and eigenvector shifts
  for (const std::string& d : cfg.tiers) {
    for (const std::string& m : cfg.methods) {
      for (const std::string& s : cfg.samples) {
        const Sample& sample = cfg.sampleSettings.at(s);
        const auto it = gkmap[d][m].find(s);
        if (it == gkmap[d][m].end() || !it->second) {
          throw JecSysError("softRadAlpha " + epoch_.name + ": no pT bin of " + d + " " + m + " " + s);
        }
        TGraphErrors& gk = *it->second;
        const Fit& fit = cfg.kfsrFits.at(sample.kfsrFit).at(m);
        const std::unique_ptr<TF1> fk =
            inputTools::makeFunction("fk_" + d + "_" + m + "_" + s, fit.formula, fit.xmin, fit.xmax, where);
        gk.Fit(fk.get(), "QRN");
        const int n = fk->GetNpar();
        TMatrixD emat(n, n);
        if (!gMinuit) throw JecSysError("softRadAlpha: the fit did not use TMinuit");
        gMinuit->mnemat(emat.GetMatrixArray(), n);

        // the macro's fke(x) = fk(x) + err(x); the stored error is |fke - fk|
        const auto value = [&](double x) { return fk->Eval(x); };
        const auto error = [&](double x) {
          const double err = fitError(*fk, emat, x);
          return std::fabs((fk->Eval(x) + 1 * err) - fk->Eval(x));
        };

        const std::string fsrDir = formatTemplate(cfg.fsrDirName, {{"dir", d}, {"eta", cfg.etaBin}});
        const std::string hkName = formatTemplate(cfg.kfsrName, {{"method", m}, {"sample", s}});
        gROOT->cd();
        std::unique_ptr<TH1D> hk(static_cast<TH1D*>(hpt.at(sample.binning)->Clone(hkName.c_str())));
        hk->Reset();
        for (int i = 0; i != gk.GetN(); ++i) {
          const int ipt = hk->FindBin(gk.GetX()[i]);
          const double pt = hk->GetBinCenter(ipt);  // "IN UL2017 to reproduce EOY2017"
          hk->SetBinContent(ipt, value(pt));
          hk->SetBinError(ipt, error(pt));
        }
        if (sample.fillEmptyBelow) {
          for (int ipt = 1; ipt != hk->GetNbinsX() + 1; ++ipt) {
            const double pt = hk->GetBinCenter(ipt);
            if (hk->GetBinContent(ipt) == 0 && pt < *sample.fillEmptyBelow) {
              hk->SetBinContent(ipt, value(pt));
              hk->SetBinError(ipt, error(pt));
            }
          }
        }
        fin->mkdir(fsrDir.c_str(), "", true);
        fin->cd(fsrDir.c_str());
        hk->Write(hk->GetName(), TObject::kOverwrite);
        gROOT->cd();

        TVectorD eigvec(n);
        const TMatrixD eigmat = emat.EigenVectors(eigvec);
        std::unique_ptr<TF1> fkeig(static_cast<TF1*>(fk->Clone((std::string(fk->GetName()) + "_eig").c_str())));
        for (int ieig = 0; ieig != n; ++ieig) {
          for (int i = 0; i != n; ++i) {
            fkeig->SetParameter(i, fk->GetParameter(i) + eigmat[i][ieig] * std::sqrt(eigvec[ieig]));
          }
          const auto shift = [&](double x) { return fkeig->Eval(x) - fk->Eval(x); };
          const std::string eigName =
              formatTemplate(cfg.eigName, {{"method", m}, {"sample", s}, {"index", ieig}});
          std::unique_ptr<TH1D> hke(static_cast<TH1D*>(hk->Clone(eigName.c_str())));
          hke->Reset();
          for (int i = 0; i != gk.GetN(); ++i) {
            const double pt = gk.GetX()[i];
            const int ipt = hke->FindBin(pt);
            hke->SetBinContent(ipt, shift(pt));
            hke->SetBinError(ipt, std::fabs(shift(pt)));
          }
          if (sample.fillEmptyBelow) {
            for (int ipt = 1; ipt != hke->GetNbinsX() + 1; ++ipt) {
              const double pt = hke->GetBinCenter(ipt);
              if (hke->GetBinContent(ipt) == 0 && pt < *sample.fillEmptyBelow) {
                hke->SetBinContent(ipt, shift(pt));
                hke->SetBinError(ipt, std::fabs(shift(pt)));
              }
            }
          }
          fin->cd(fsrDir.c_str());
          hke->Write(hke->GetName(), TObject::kOverwrite);
          gROOT->cd();
        }
      }
    }
  }
  fin->Close();
  gROOT->cd();
}
