#include "GlobalFitSyst.h"

#include <cmath>

#include "JecSysError.h"
#include "TF1.h"
#include "TFile.h"
#include "TH1D.h"
#include "TMatrixD.h"
#include "TROOT.h"
#include "TVectorD.h"
#include "TextTools.h"

namespace {

const char* kClass = "GlobalFitSyst";

using Settings = GlobalFitSyst::Settings;

std::map<std::string, GlobalFitSyst::Function> parseFunctions(const SettingsReader& block) {
  std::map<std::string, GlobalFitSyst::Function> functions;
  const nlohmann::json& list = block.get<nlohmann::json>("functions");
  if (!list.is_object()) throw JecSysError(block.where() + ": 'functions' must be an object");
  for (auto it = list.begin(); it != list.end(); ++it) {
    const SettingsReader f(it.value(), block.where() + ".functions." + it.key(), {"formula", "range", "parameters"});
    const auto [xmin, xmax] = f.range("range");
    functions[it.key()] = {f.get<std::string>("formula"), xmin, xmax, f.get<std::vector<double>>("parameters")};
  }
  return functions;
}

// new TF1(name, formula, range) with the parameters of the configuration.
std::unique_ptr<TF1> makeFunction(const std::string& name, const GlobalFitSyst::Function& spec,
                                  const std::string& where) {
  auto function = inputTools::makeFunction(name, spec.formula, spec.xmin, spec.xmax, where);
  if (static_cast<int>(spec.parameters.size()) != function->GetNpar()) {
    throw JecSysError(where + ": " + name + " has " + std::to_string(function->GetNpar()) + " parameters, " +
                      std::to_string(spec.parameters.size()) + " given");
  }
  function->SetParameters(spec.parameters.data());
  return function;
}

// hist->Clone(name) (attached to the current directory), emptied.
std::unique_ptr<TH1> cloneReset(const TH1& hist, const std::string& name) {
  std::unique_ptr<TH1> clone(static_cast<TH1*>(hist.Clone(name.c_str())));
  clone->Reset();
  return clone;
}

}  // namespace

Settings Settings::parse(const nlohmann::json& json, const std::string& where) {
  const SettingsReader r(json, where, {"etaDir", "fsrDir", "sysDir", "multijetJer", "gamMass", "hadwFitProb"});
  Settings s;
  s.etaDir = r.get<std::string>("etaDir");
  s.fsrDir = r.get<std::string>("fsrDir");
  s.sysDir = r.get<std::string>("sysDir");

  const SettingsReader jer =
      r.child("multijetJer", {"enabled", "mode", "binning", "clone", "output", "ptRange", "scale", "functions"});
  MultijetJer& j = s.multijetJer;
  j.enabled = jer.get<bool>("enabled");
  j.mode = jer.get<std::string>("mode");
  if (j.mode != "leading" && j.mode != "recoil" && j.mode != "ptave") {
    throw JecSysError(jer.where() + ": mode must be leading, recoil or ptave");
  }
  j.binning = jer.get<std::string>("binning");
  j.clone = jer.get<std::string>("clone");
  j.output = jer.get<std::string>("output");
  std::tie(j.ptMin, j.ptMax) = jer.range("ptRange");
  j.scale = jer.get<double>("scale");
  j.functions = parseFunctions(jer);
  for (const char* key : {"leading", "recoil"}) {
    if (!j.functions.count(key)) throw JecSysError(jer.where() + ": functions needs '" + key + "'");
  }

  const SettingsReader mass =
      r.child("gamMass", {"enabled", "binning", "formula", "range", "errorMatrix", "ptFactor", "output"});
  GamMass& m = s.gamMass;
  m.enabled = mass.get<bool>("enabled");
  m.binning = mass.get<std::string>("binning");
  m.formula = mass.get<std::string>("formula");
  std::tie(m.xmin, m.xmax) = mass.range("range");
  m.errorMatrix = mass.get<std::vector<std::vector<double>>>("errorMatrix");
  for (std::size_t i = 0; i != m.errorMatrix.size(); ++i) {
    if (m.errorMatrix[i].size() != m.errorMatrix.size()) throw JecSysError(mass.where() + ": errorMatrix is not square");
    for (std::size_t k = 0; k != i; ++k) {
      if (m.errorMatrix[i][k] != m.errorMatrix[k][i]) throw JecSysError(mass.where() + ": errorMatrix is not symmetric");
    }
  }
  m.ptFactor = mass.get<double>("ptFactor");
  m.output = mass.get<std::string>("output");

  const SettingsReader fitProb = r.child("hadwFitProb", {"enabled", "binning", "scale", "functions", "outputs"});
  HadwFitProb& f = s.hadwFitProb;
  f.enabled = fitProb.get<bool>("enabled");
  f.binning = fitProb.get<std::string>("binning");
  f.scale = fitProb.get<double>("scale");
  f.functions = parseFunctions(fitProb);
  for (const auto& entry : fitProb.get<std::vector<nlohmann::json>>("outputs")) {
    const SettingsReader o(entry, fitProb.where() + ".outputs", {"name", "function", "minus"});
    HadwFitProb::Output output{o.get<std::string>("name"), o.get<std::string>("function"),
                               o.has("minus") ? o.get<std::string>("minus") : ""};
    for (const std::string& function : {output.function, output.minus}) {
      if (!function.empty() && !f.functions.count(function)) {
        throw JecSysError(o.where() + ": unknown function '" + function + "'");
      }
    }
    f.outputs.push_back(output);
  }

  return s;
}

GlobalFitSyst::GlobalFitSyst(const Epoch& epoch)
    : epoch_(epoch),
      settings_(Settings::parse(inputTools::loadSettings(kClass, epoch), inputTools::settingsWhere(kClass, epoch))),
      style_(inputTools::loadSettings("TdrStyle", epoch), inputTools::settingsWhere("TdrStyle", epoch)) {}

void GlobalFitSyst::run(const std::string& path) {
  const Settings& cfg = settings_;
  const std::string where = inputTools::settingsWhere(kClass, epoch_);
  inputTools::requireFile(path, name());
  style_.setAsInChain();
  TDirectory* curdir = gDirectory;
  std::unique_ptr<TFile> fout = inputTools::openFile(path, "UPDATE");
  if (!fout->cd(textTools::split(cfg.etaDir, '/')[0].c_str())) throw JecSysError(path + ": no directory " + cfg.etaDir);
  TDirectory* d2 = fout->GetDirectory(cfg.etaDir.c_str());
  if (!d2 || !d2->cd(cfg.fsrDir.c_str())) {
    throw JecSysError(path + ": no directory " + cfg.etaDir + "/" + cfg.fsrDir + " (run softRadAlpha first)");
  }
  if (!d2->FindObject(cfg.sysDir.c_str())) d2->mkdir(cfg.sysDir.c_str());
  if (!d2->cd(cfg.sysDir.c_str())) throw JecSysError(path + ": cannot create " + cfg.etaDir + "/" + cfg.sysDir);
  TDirectory* dsys = d2->GetDirectory(cfg.sysDir.c_str());
  dsys->cd();
  curdir->cd();

  if (cfg.multijetJer.enabled) {
    const MultijetJer& c = cfg.multijetJer;
    const std::unique_ptr<TF1> fRecoil = makeFunction("frecoil", c.functions.at("recoil"), where);
    const std::unique_ptr<TF1> fLeading = makeFunction("fleading", c.functions.at("leading"), where);
    TH1* hist = inputTools::get<TH1>(*d2, c.binning, path);
    const std::unique_ptr<TH1> out = cloneReset(*hist, c.clone);
    for (int i = 1; i != hist->GetNbinsX() + 1; ++i) {
      const double pt = hist->GetBinCenter(i);
      if (c.ptMin < pt && pt < c.ptMax) {
        if (c.mode == "leading") {
          out->SetBinContent(i, c.scale * fLeading->Eval(pt));
        } else if (c.mode == "recoil") {
          out->SetBinContent(i, c.scale * fRecoil->Eval(pt));
        } else {
          out->SetBinContent(i, c.scale * 0.5 * (fLeading->Eval(pt) + fRecoil->Eval(pt)));
        }
      }
    }
    dsys->cd();
    out->Write(c.output.c_str(), TObject::kOverwrite);
    curdir->cd();
  }

  if (cfg.gamMass.enabled) {
    const GamMass& c = cfg.gamMass;
    TH1* hk = inputTools::get<TH1>(*d2, c.binning, path);
    const int n = static_cast<int>(c.errorMatrix.size());
    TMatrixD emat(n, n);
    for (int i = 0; i != n; ++i) {
      for (int k = 0; k != n; ++k) emat[i][k] = c.errorMatrix[i][k];
    }
    TVectorD eigvec(n);
    const TMatrixD eigmat = emat.EigenVectors(eigvec);
    const std::unique_ptr<TF1> fkeig = inputTools::makeFunction("fkeig", c.formula, c.xmin, c.xmax, where);
    for (int ieig = 0; ieig != n; ++ieig) {
      for (int i = 0; i != n; ++i) fkeig->SetParameter(i, eigmat[i][ieig] * std::sqrt(eigvec[ieig]));
      const std::unique_ptr<TH1> hke = cloneReset(*hk, textTools::formatTemplate(c.output, {{"eig", ieig}}));
      for (int i = 1; i != hk->GetNbinsX() + 1; ++i) {
        const double pt = hk->GetBinCenter(i);
        hke->SetBinContent(i, fkeig->Eval(c.ptFactor * pt));
      }
      dsys->cd();
      hke->Write(hke->GetName(), TObject::kOverwrite);
      curdir->cd();
    }
  }

  if (cfg.hadwFitProb.enabled) {
    const HadwFitProb& c = cfg.hadwFitProb;
    TH1* hk = inputTools::get<TH1>(*d2, c.binning, path);
    std::map<std::string, std::unique_ptr<TF1>> functions;
    for (const auto& [name, spec] : c.functions) functions[name] = makeFunction(name, spec, where);
    std::vector<std::unique_ptr<TH1>> outputs;
    for (const HadwFitProb::Output& spec : c.outputs) {
      outputs.push_back(cloneReset(*hk, spec.name));
      TH1* hist = outputs.back().get();
      TF1* main = functions.at(spec.function).get();
      TF1* minus = spec.minus.empty() ? nullptr : functions.at(spec.minus).get();
      for (int i = 1; i != hist->GetNbinsX() + 1; ++i) {
        const double pt = hist->GetBinCenter(i);
        hist->SetBinContent(i, minus ? c.scale * (main->Eval(pt) - minus->Eval(pt)) : c.scale * main->Eval(pt));
      }
    }
    dsys->cd();
    for (std::size_t k = 0; k != outputs.size(); ++k) outputs[k]->Write(c.outputs[k].name.c_str(), TObject::kOverwrite);
    curdir->cd();
  }

  fout->Close();
  curdir->cd();
}
