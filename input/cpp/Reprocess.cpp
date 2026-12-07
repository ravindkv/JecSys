#include "Reprocess.h"

#include <cstdio>

#include "GraphMaker.h"
#include "JecBands.h"
#include "JecSysError.h"
#include "TFile.h"
#include "TH1D.h"
#include "TH2.h"
#include "TProfile.h"
#include "TROOT.h"
#include "TextTools.h"

namespace {
const char* kClass = "Reprocess";
}

Reprocess::Reprocess(const Inputs& inputs, const Epoch& epoch, const std::string& jecInversion)
    : epoch_(epoch),
      settings_(ReprocessSettings::parse(inputTools::loadSettings(kClass, epoch), inputTools::settingsWhere(kClass, epoch),
                                         inputs)),
      samples_(settings_),
      style_(inputTools::loadSettings("TdrStyle", epoch), inputTools::settingsWhere("TdrStyle", epoch)) {
  if (!jecInversion.empty()) {
    JecInverter::parseMode(jecInversion);  // checks the name
    settings_.inversion = jecInversion;
  }
}

Reprocess::~Reprocess() = default;

TFile& Reprocess::open(const std::string& path) {
  files_.push_back(inputTools::openFile(path));  // becomes the current directory, as 'new TFile'
  return *files_.back();
}

void Reprocess::openInputs() {
  // The files of the samples of the epoch, in the order of reprocess.C.
  const ReprocessSettings& s = settings_;
  const auto uses = [&](const std::string& sample) {
    for (const std::string& name : samples_.names()) {
      if (name == sample) return true;
    }
    return false;
  };
  for (const char* key : {"multijet", "incjet", "hadw", "gamjet"}) {
    if (uses(key)) inputs_[key] = &open(s.input(key));
  }
  if (uses("pfjet")) {
    inputs_["pfjet_data"] = &open(s.input("pfjet_data"));
    inputs_["pfjet_mc"] = &open(s.input("pfjet_mc"));
  }
  for (const char* key : {"zmmjet", "zeejet"}) {
    if (!uses(key)) continue;
    TFile& file = open(s.input(key));
    if (!file.cd(s.zllDirectory.c_str())) {
      throw JecSysError(std::string(file.GetName()) + ": no directory '" + s.zllDirectory + "'");
    }
    inputs_[key] = file.GetDirectory(s.zllDirectory.c_str());
  }
}

void Reprocess::run(const std::string& path) {
  // The first setTDRStyle() call of a fresh ROOT session, as reprocess.C (also when an
  // earlier epoch of the same process changed the style).
  style_.setAsFirst();
  textTools::makeDirs(textTools::dirName(path));
  std::unique_ptr<TFile> fout(TFile::Open(path.c_str(), "RECREATE"));
  if (!fout || fout->IsZombie()) throw JecSysError("Cannot create " + path);
  openInputs();
  GraphMaker graphs(settings_, samples_, epoch_.corLevel, epoch_.name);
  graphs.makeCorrectionFunctions();
  TFile& weights = open(settings_.etaWeights);
  auto* h2pteta = dynamic_cast<TH2*>(weights.Get(settings_.etaWeightsObject.c_str()));
  if (!h2pteta) throw JecSysError(settings_.etaWeights + ": no TH2 " + settings_.etaWeightsObject);
  graphs.setInputs(inputs_);
  graphs.makeAll(*fout);
  gROOT->cd();
  JecBands(settings_, epoch_.corLevel, epoch_.name, JecInverter::parseMode(settings_.inversion)).make(*fout, *h2pteta);
  fout->Close();
  for (auto it = files_.rbegin(); it != files_.rend(); ++it) (*it)->Close();
  files_.clear();
  inputs_.clear();
  gROOT->cd();
}
