#include "MakeCard.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "InputFile.h"
#include "JecSysError.h"
#include "OutputFile.h"
#include "TF1.h"
#include "TGraphErrors.h"
#include "TH1D.h"
#include "TextTools.h"

namespace {

std::string etaBinName(const std::pair<double, double>& etaRange) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "eta%02.0f-%02.0f", 10 * etaRange.first, 10 * etaRange.second);
  return buffer;
}

std::string graphName(const std::string& quantity, const std::string& sample, int alpha) {
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "_a%02d", alpha);
  return quantity + "_" + sample + buffer;
}

// Remove points without content or without uncertainty (as globalFitL3Res.C).
void removeEmptyPoints(TGraphErrors& graph) {
  for (int i = graph.GetN() - 1; i != -1; --i) {
    if (graph.GetY()[i] == 0 || graph.GetEY()[i] == 0) graph.RemovePoint(i);
  }
}

FsrMethod parseFsrMethod(const std::string& text, const std::string& where) {
  if (text == "alpha") return FsrMethod::Alpha;
  if (text == "hdm") return FsrMethod::Hdm;
  if (text == "none") return FsrMethod::None;
  throw JecSysError(where + ": fsr must be 'alpha', 'hdm' or 'none', not '" + text + "'");
}

bool isSet(const nlohmann::json& node, const std::string& key) {
  return node.contains(key) && !node.at(key).is_null();
}

}  // namespace

// ---------------------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------------------
MakeCardConfig MakeCardConfig::fromJson(const nlohmann::json& settings, const std::string& where) {
  using Json = nlohmann::json;
  ConfigFile::checkKeys(settings,
                        {"etaRange", "ptMin", "methods", "samples", "sampleSettings", "fsr",
                         "mpfScaleOnAllMethods", "sources", "sourceSettings", "pfFractions", "jesRef"},
                        where);
  MakeCardConfig config;
  const auto eta = ConfigFile::get<std::vector<double>>(settings, "etaRange", where);
  if (eta.size() != 2) throw JecSysError(where + ": etaRange must be [min, max]");
  config.etaRange = {eta[0], eta[1]};
  config.ptMin = ConfigFile::get<double>(settings, "ptMin", where);
  config.methods = ConfigFile::get<std::vector<std::string>>(settings, "methods", where);
  config.samples = ConfigFile::get<std::vector<std::string>>(settings, "samples", where);
  config.mpfScaleOnAllMethods = ConfigFile::get<bool>(settings, "mpfScaleOnAllMethods", where);
  config.jesRef = ConfigFile::get<std::string>(settings, "jesRef", where);
  if (config.methods.empty() || config.samples.empty()) {
    throw JecSysError(where + ": 'methods' and 'samples' must not be empty");
  }

  {
    const std::string sub = where + ": fsr";
    const auto fsr = ConfigFile::get<Json>(settings, "fsr", where);
    ConfigFile::checkKeys(fsr, {"nEigenvectors", "alphaRef", "alphaEffMax", "alphaCorrection", "alphaEigenvector",
                                "hdmCorrection", "hdmEigenvector", "hdmEigenvectors"},
                          sub);
    FsrSettings& f = config.fsr;
    f.nEigenvectors = ConfigFile::get<int>(fsr, "nEigenvectors", sub);
    f.alphaRef = ConfigFile::get<double>(fsr, "alphaRef", sub);
    f.alphaEffMax = ConfigFile::get<double>(fsr, "alphaEffMax", sub);
    f.alphaCorrection = ConfigFile::get<std::string>(fsr, "alphaCorrection", sub);
    f.alphaEigenvector = ConfigFile::get<std::string>(fsr, "alphaEigenvector", sub);
    f.hdmCorrection = ConfigFile::get<std::string>(fsr, "hdmCorrection", sub);
    f.hdmEigenvector = ConfigFile::get<std::string>(fsr, "hdmEigenvector", sub);
    f.hdmEigenvectors = ConfigFile::get<std::vector<std::string>>(fsr, "hdmEigenvectors", sub);
    if (f.nEigenvectors < 1) throw JecSysError(sub + ": nEigenvectors must be at least 1");
  }

  const auto perSample = ConfigFile::get<Json>(settings, "sampleSettings", where);
  for (const std::string& sample : config.samples) {
    const std::string sub = where + ": sampleSettings." + sample;
    if (!perSample.contains(sample)) throw JecSysError(sub + " is missing");
    const Json& node = perSample[sample];
    ConfigFile::checkKeys(node, {"kind", "alpha", "fsr", "ptReco", "crecoil", "scale", "mpfScale", "refIovJes"}, sub);
    SampleSettings s;
    s.kind = parseChannelKind(ConfigFile::get<std::string>(node, "kind", sub));
    if (s.kind == ChannelKind::PfFraction) throw JecSysError(sub + ": use 'pfFractions' for PF channels");
    s.alpha = ConfigFile::get<int>(node, "alpha", sub);
    s.fsr = parseFsrMethod(ConfigFile::get<std::string>(node, "fsr", sub), sub);
    if (s.fsr == FsrMethod::Hdm && static_cast<int>(config.fsr.hdmEigenvectors.size()) < config.fsr.nEigenvectors) {
      throw JecSysError(sub + ": fsr.hdmEigenvectors has fewer names than fsr.nEigenvectors");
    }
    if (isSet(node, "ptReco")) s.ptReco = ConfigFile::get<double>(node, "ptReco", sub);
    if (s.kind == ChannelKind::Multijet) {
      s.crecoil = ConfigFile::get<std::map<std::string, std::string>>(node, "crecoil", sub);
      for (const std::string& method : config.methods) {
        if (!s.crecoil.count(method)) throw JecSysError(sub + ": crecoil has no graph for method " + method);
      }
    }
    if (isSet(node, "scale")) s.scale = ConfigFile::get<double>(node, "scale", sub);
    if (isSet(node, "mpfScale")) s.mpfScale = ConfigFile::get<double>(node, "mpfScale", sub);
    if (isSet(node, "refIovJes")) s.refIovJes = ConfigFile::get<std::string>(node, "refIovJes", sub);
    config.sampleSettings[sample] = s;
  }

  const auto sourceSettings = ConfigFile::get<Json>(settings, "sourceSettings", where);
  for (const std::string& name : ConfigFile::get<std::vector<std::string>>(settings, "sources", where)) {
    const std::string sub = where + ": sourceSettings." + name;
    if (!sourceSettings.contains(name)) throw JecSysError(sub + " is missing");
    const Json& node = sourceSettings[name];
    ConfigFile::checkKeys(node, {"object", "from", "appliesTo", "oneMinusFunction"}, sub);
    ExtraSource source;
    source.name = name;
    source.object = ConfigFile::get<std::string>(node, "object", sub);
    const std::string from = ConfigFile::get<std::string>(node, "from", sub);
    if (from == "epoch") {
      source.from = ExtraSource::From::Epoch;
    } else if (from == "refIov") {
      source.from = ExtraSource::From::RefIov;
    } else if (from == "refIovFit") {
      source.from = ExtraSource::From::RefIovFit;
    } else {
      throw JecSysError(sub + ": from must be 'epoch', 'refIov' or 'refIovFit'");
    }
    source.appliesTo = ConfigFile::get<std::vector<std::string>>(node, "appliesTo", sub);
    if (isSet(node, "oneMinusFunction")) {
      const auto function = ConfigFile::get<Json>(node, "oneMinusFunction", sub);
      ConfigFile::checkKeys(function, {"formula", "parameters"}, sub + ".oneMinusFunction");
      source.oneMinusFormula = ConfigFile::get<std::string>(function, "formula", sub + ".oneMinusFunction");
      source.formulaParameters =
          ConfigFile::get<std::vector<double>>(function, "parameters", sub + ".oneMinusFunction");
    }
    const bool repeated = name.find("{index}") != std::string::npos;
    if (repeated != (source.object.find("{index}") != std::string::npos)) {
      throw JecSysError(sub + ": either both the name and the object contain {index} or neither does");
    }
    config.sources.push_back(source);
  }

  const auto pf = ConfigFile::get<Json>(settings, "pfFractions", where);
  ConfigFile::checkKeys(pf, {"fractions", "samples"}, where + ": pfFractions");
  config.pfFractions = ConfigFile::get<std::vector<std::string>>(pf, "fractions", where + ": pfFractions");
  for (const Json& node : ConfigFile::get<Json>(pf, "samples", where + ": pfFractions")) {
    const std::string sub = where + ": pfFractions.samples";
    ConfigFile::checkKeys(node, {"sample", "alpha", "delta", "ptRange"}, sub);
    PfSample s;
    s.sample = ConfigFile::get<std::string>(node, "sample", sub);
    s.alpha = ConfigFile::get<int>(node, "alpha", sub);
    s.delta = ConfigFile::get<double>(node, "delta", sub);
    const auto range = ConfigFile::get<std::vector<double>>(node, "ptRange", sub);
    if (range.size() != 2) throw JecSysError(sub + ": ptRange must be [min, max]");
    s.ptRange = {range[0], range[1]};
    config.pfSamples.push_back(s);
  }
  return config;
}

// ---------------------------------------------------------------------------------------
// MakeCard
// ---------------------------------------------------------------------------------------
MakeCard::MakeCard(MakeCardConfig config, const Inputs& inputs, std::string resolvedConfigText)
    : config_(std::move(config)), inputs_(inputs), resolvedConfigText_(std::move(resolvedConfigText)) {}

Datacard MakeCard::run(const Epoch& epoch) const {
  const std::string etaBin = etaBinName(config_.etaRange);
  const std::string dir = "ratio/" + etaBin + "/";
  const InputFile forfit(epoch.forfit);
  const std::string shapesFile = "shapes.root";  // relative to the card
  const std::string cardDir = inputs_.cardDir(epoch);
  const FsrSettings& fsr = config_.fsr;

  // A source of the reference IOV is not copied: the card points to the shapes file
  // of that IOV, so the dependency is visible in the card.
  const Epoch& refEpoch = inputs_.epoch(epoch.refIov);
  const std::string refShapes = inputs_.shapesPath(refEpoch);
  // Results of the fit of the reference IOV (2016GH: hjesfit of 2016BCDEF) are copied.
  const std::string refFit = inputs_.postfitDir(refEpoch) + "/fit.root";
  std::unique_ptr<InputFile> refFitFile;
  const auto openRefFit = [&]() -> const InputFile& {
    if (epoch.isRefIov()) {
      throw JecSysError("Epoch " + epoch.name + " is a reference IOV; it cannot use the fit result of its "
                        "reference IOV (config/MakeCard.json: refIovJes, from: refIovFit)");
    }
    if (!refFitFile) {
      if (!textTools::fileExists(refFit)) {
        throw JecSysError("Epoch " + epoch.name + " needs the fit result of its reference IOV: " + refFit +
                          " is missing. Run './runFit -e " + refEpoch.name + "' first.");
      }
      refFitFile = std::make_unique<InputFile>(refFit);
    }
    return *refFitFile;
  };

  Datacard card;
  card.setBaseDir(cardDir);
  card.headerComments = {
      "Datacard for the JEC L3Res global fit, epoch " + epoch.name + " (" + epoch.corLevel + ", " +
          etaBin + ")",
      "Written by jecMakeCard from config/MakeCard.json and " + epoch.forfit,
      "DO NOT EDIT BY HAND: change config/MakeCard.json and run jecMakeCard again.",
      "Format: doc/datacard.md",
  };
  card.epoch = epoch.name;
  card.corLevel = epoch.corLevel;
  card.etaBin = etaBin;
  card.ptMin = config_.ptMin;
  card.shapes.push_back({"data", "*", shapesFile, "data/$CHANNEL"});
  card.shapes.push_back({"*", "*", shapesFile, "nuisance/$NUISANCE"});

  OutputFile out(cardDir + "/" + shapesFile);

  const auto fsrName = [](const std::string& pattern, const std::string& method, const std::string& sample,
                          const textTools::TemplateValues& extra) {
    textTools::TemplateValues values = extra;
    values.emplace("method", method);
    values.emplace("sample", sample);
    return textTools::formatTemplate(pattern, values);
  };
  // alpha_eff of the alpha FSR correction at pT.
  const auto alphaEff = [&fsr](const SampleSettings& s, double pt) {
    return std::min(std::max(fsr.alphaRef, s.ptReco / pt), fsr.alphaEffMax);
  };

  // ---- response channels: data with the FSR correction applied ----
  struct ChannelInfo {
    std::string name, method, sample;
  };
  std::vector<ChannelInfo> responseChannels;
  std::vector<std::string> refFitObjects;  // provenance
  for (const std::string& method : config_.methods) {
    for (const std::string& sample : config_.samples) {
      const SampleSettings& settings = config_.sampleSettings.at(sample);
      const std::string channel = method + "_" + sample;
      responseChannels.push_back({channel, method, sample});

      auto graph = forfit.get<TGraphErrors>(dir + graphName(method, sample, settings.alpha));
      removeEmptyPoints(*graph);

      // Data scaled by the JES of the reference IOV's fit (2016GH incjet: was hjesfitref).
      std::unique_ptr<TH1D> refJes;
      if (!settings.refIovJes.empty()) {
        refJes = openRefFit().get<TH1D>(dir + settings.refIovJes);
        refFitObjects.push_back(dir + settings.refIovJes);
      }

      std::unique_ptr<TH1D> correction;
      if (settings.fsr == FsrMethod::Alpha) {
        correction = forfit.get<TH1D>(dir + fsrName(fsr.alphaCorrection, method, sample, {}));
      } else if (settings.fsr == FsrMethod::Hdm) {
        correction = forfit.get<TH1D>(dir + fsrName(fsr.hdmCorrection, method, sample, {}));
      }
      for (int i = 0; i != graph->GetN(); ++i) {
        const double pt = graph->GetX()[i];
        const double r = graph->GetY()[i];
        // Same operations as globalFitL3Res.C: scale * l1 * r * kfsr with l1 = 1 and
        // scale = 1 unless the data are scaled by the reference IOV's JES.
        double kfsr = 1;
        if (settings.fsr == FsrMethod::Alpha) {
          kfsr = 1. / (1 + alphaEff(settings, pt) * correction->GetBinContent(correction->FindBin(pt)));
        } else if (settings.fsr == FsrMethod::Hdm) {
          kfsr = (r + correction->GetBinContent(correction->FindBin(pt))) / r;
        }
        const double scale = refJes ? refJes->GetBinContent(refJes->FindBin(pt)) : 1.;
        graph->SetPoint(i, pt, scale * 1. * r * kfsr);
      }
      if (settings.fsr == FsrMethod::Hdm) {
        // The additive correction, for the refitted FSR output (hkfsr2_*) of FitDiagnostics.
        out.write("fsr/" + channel, *correction);
        card.aux.push_back({"fsr", channel, shapesFile, "fsr/$CHANNEL"});
      }
      graph->SetName(channel.c_str());
      out.write("data/" + channel, *graph);

      CardChannel cardChannel;
      cardChannel.name = channel;
      cardChannel.kind = settings.kind;
      card.channels.push_back(cardChannel);

      if (settings.kind == ChannelKind::Multijet) {
        const std::string& name = settings.crecoil.at(method);
        const auto crecoil = forfit.get<TGraphErrors>(dir + name);
        if (crecoil->GetN() < graph->GetN()) {
          throw JecSysError(epoch.forfit + ": " + name + " has fewer points than " + channel);
        }
        out.write("aux/crecoil_" + channel, *crecoil);
        card.aux.push_back({"crecoil", channel, shapesFile, "aux/crecoil_$CHANNEL"});
      }
    }
  }
  // ---- PF-composition channels ----
  for (const PfSample& pf : config_.pfSamples) {
    for (const std::string& fraction : config_.pfFractions) {
      const std::string channel = fraction + "_" + pf.sample;
      auto graph = forfit.get<TGraphErrors>(dir + graphName(fraction, pf.sample, pf.alpha));
      graph->SetName(channel.c_str());
      out.write("data/" + channel, *graph);
      CardChannel cardChannel;
      cardChannel.name = channel;
      cardChannel.kind = ChannelKind::PfFraction;
      cardChannel.fraction = fraction;
      cardChannel.delta = pf.delta;
      cardChannel.ptRange = pf.ptRange;
      card.channels.push_back(cardChannel);
    }
  }

  // ---- closure reference and output binning ----
  if (epoch.corLevel == "L1L2L3Res") {
    out.write("aux/jesRef", *forfit.get<TH1D>(dir + config_.jesRef));
    card.aux.push_back({"jesRef", "*", shapesFile, "aux/jesRef"});
  }
  {
    auto binning = InputFile(epoch.ptBinning.file).get<TH1D>(epoch.ptBinning.object);
    binning->Reset();
    binning->SetName("ptBinning");
    out.write("aux/ptBinning", *binning);
    card.aux.push_back({"ptBinning", "*", shapesFile, "aux/ptBinning"});
  }

  // ---- nuisances, in the order of globalFitL3Res.C ----
  const auto newNuisance = [&card](const std::string& name, CardNuisance::Type type) -> CardNuisance& {
    if (card.nuisanceIndex(name) >= 0) throw JecSysError("MakeCard: two nuisances are called " + name);
    CardNuisance nuisance;
    nuisance.name = name;
    nuisance.type = type;
    nuisance.values.resize(card.channels.size());
    card.nuisances.push_back(nuisance);
    return card.nuisances.back();
  };

  // 1. FSR eigenvectors: nEigenvectors per channel (eigenvector-major, then method, then
  // sample). An eigenvector that does not exist, and every one of a sample without FSR
  // correction, is an inactive parameter, as in the old fit.
  CardGroup fsrGroup{"fsr", {}};
  for (int index = 0; index != fsr.nEigenvectors; ++index) {
    for (const ChannelInfo& channel : responseChannels) {
      const SampleSettings& settings = config_.sampleSettings.at(channel.sample);
      const std::string eigenvector =
          settings.fsr == FsrMethod::Hdm ? fsr.hdmEigenvectors[index] : "eig" + std::to_string(index);
      const std::string name = "fsr_" + eigenvector + "_" + channel.name;
      CardNuisance& nuisance = newNuisance(name, CardNuisance::Type::Shape);
      fsrGroup.nuisances.push_back(name);
      if (settings.fsr == FsrMethod::None) {
        nuisance.comment = "inactive: no FSR correction for " + channel.sample;
        continue;
      }
      const std::string object =
          settings.fsr == FsrMethod::Hdm
              ? fsrName(fsr.hdmEigenvector, channel.method, channel.sample, {{"eigenvector", eigenvector}})
              : fsrName(fsr.alphaEigenvector, channel.method, channel.sample, {{"index", index}});
      auto hist = forfit.find<TH1D>(dir + object);
      if (!hist) {
        if (index == 0) throw JecSysError(epoch.forfit + ": " + dir + object + " not found");
        nuisance.comment = "inactive: " + object + " does not exist";
        continue;
      }
      if (settings.fsr == FsrMethod::Alpha) {
        for (int bin = 1; bin != hist->GetNbinsX() + 1; ++bin) {
          hist->SetBinContent(bin, alphaEff(settings, hist->GetBinCenter(bin)) * hist->GetBinContent(bin));
        }
      }
      hist->SetName(name.c_str());
      out.write("nuisance/" + name, *hist);
      nuisance.values[card.channelIndex(channel.name)] = 1;
    }
  }
  card.groups.push_back(fsrGroup);

  // 2. + 3. Flat scale nuisances. "scale" acts on every method of the sample and exists
  // only if the pT-balance method is fitted; "mpfscale" exists only if MPF is fitted
  // and acts on MPF alone or, with mpfScaleOnAllMethods, on every method (as the
  // "hdmscale" of the UL16 fit).
  const auto hasMethod = [this](const std::string& method) {
    return std::find(config_.methods.begin(), config_.methods.end(), method) != config_.methods.end();
  };
  const auto addFlat = [&](const std::string& prefix, std::optional<double> SampleSettings::*member,
                           const std::string& requiredMethod, bool onlyRequiredMethod) {
    if (!hasMethod(requiredMethod)) return;
    for (const std::string& sample : config_.samples) {
      const std::optional<double>& value = config_.sampleSettings.at(sample).*member;
      if (!value) continue;
      CardNuisance& nuisance = newNuisance(prefix + "_" + sample, CardNuisance::Type::Flat);
      for (const ChannelInfo& channel : responseChannels) {
        if (channel.sample != sample) continue;
        if (onlyRequiredMethod && channel.method != requiredMethod) continue;
        nuisance.values[card.channelIndex(channel.name)] = *value;
      }
    }
  };
  addFlat("scale", &SampleSettings::scale, "ptchs", false);
  addFlat("mpfscale", &SampleSettings::mpfScale, "mpfchs1", !config_.mpfScaleOnAllMethods);

  // 4. Histogram sources, from the pre-fit file of this epoch or of its reference IOV,
  // or from the fit result of the reference IOV.
  std::unique_ptr<InputFile> refForfit;
  for (const ExtraSource& source : config_.sources) {
    std::vector<int> targets;
    for (const std::string& channel : source.appliesTo) {
      const int index = card.channelIndex(channel);
      if (index >= 0) targets.push_back(index);
    }
    if (targets.empty()) continue;  // none of its channels is in this fit

    const bool repeated = source.name.find("{index}") != std::string::npos;
    for (int index = 0;; ++index) {
      const textTools::TemplateValues values{{"index", index}};
      const std::string name = repeated ? textTools::formatTemplate(source.name, values) : source.name;
      const std::string object = repeated ? textTools::formatTemplate(source.object, values) : source.object;

      if (source.from == ExtraSource::From::RefIov && !epoch.isRefIov()) {
        if (!InputFile(refShapes).has("nuisance/" + name)) {
          if (repeated && index > 0) break;
          throw JecSysError(refShapes + " has no nuisance/" + name + "; remake the card of " + refEpoch.name);
        }
        CardNuisance& nuisance = newNuisance(name, CardNuisance::Type::Shape);
        for (const int target : targets) nuisance.values[target] = 1;
        nuisance.comment = "from refIov " + refEpoch.name;
        card.shapes.push_back({name, "*", textTools::relativePath(refShapes, cardDir), "nuisance/$NUISANCE"});
      } else {
        const InputFile* file = &forfit;
        if (source.from == ExtraSource::From::RefIov) {
          // the reference IOV itself
        } else if (source.from == ExtraSource::From::RefIovFit) {
          file = &openRefFit();
        }
        auto hist = file->find<TH1D>(dir + object);
        if (!hist) {
          if (repeated && index > 0) break;
          throw JecSysError(file->path() + ": " + dir + object + " not found (source " + name + ")");
        }
        if (!source.oneMinusFormula.empty()) {
          // e.g. the L1 bias of Z+jet: 1 - f(pT) on the binning of `object`
          TF1 function((name + "_function").c_str(), source.oneMinusFormula.c_str(), 10, 3500,
                       TF1::EAddToList::kNo);
          if (function.GetNpar() != static_cast<int>(source.formulaParameters.size())) {
            throw JecSysError("source " + name + ": the formula has " + std::to_string(function.GetNpar()) +
                              " parameters, the configuration " +
                              std::to_string(source.formulaParameters.size()));
          }
          function.SetParameters(source.formulaParameters.data());
          for (int bin = 1; bin != hist->GetNbinsX() + 1; ++bin) {
            const double pt = hist->GetBinCenter(bin);
            hist->SetBinContent(bin, 1 - function.Eval(pt));
            hist->SetBinError(bin, std::fabs(1 - function.Eval(pt)));
          }
        }
        CardNuisance& nuisance = newNuisance(name, CardNuisance::Type::Shape);
        for (const int target : targets) nuisance.values[target] = 1;
        if (source.from == ExtraSource::From::RefIovFit) {
          nuisance.comment = "from the fit of refIov " + refEpoch.name;
          refFitObjects.push_back(dir + object);
        }
        hist->SetName(name.c_str());
        out.write("nuisance/" + name, *hist);
      }
      if (!repeated) break;
    }
  }

  // ---- provenance ----
  out.writeText("_meta/makeCard/config", resolvedConfigText_);
  out.writeText("_meta/makeCard/forfit", epoch.forfit);
  out.writeText("_meta/makeCard/refIov", epoch.refIov);
  if (!refFitObjects.empty()) {
    out.writeText("_meta/makeCard/refIovFit", refFit + ": " + textTools::join(refFitObjects, ", "));
    card.headerComments.push_back("Uses the fit result of the reference IOV: " + refFit);
  }

  card.validate();  // before anything is replaced on disk
  out.commit();
  card.write(cardDir + "/datacard.txt");
  return card;
}
