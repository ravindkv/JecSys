#include "ReprocessSettings.h"

#include "InputStep.h"
#include "Inputs.h"
#include "JecSysError.h"
#include "TextTools.h"

namespace {

using Json = nlohmann::json;
using Rule = ReprocessSettings::Rule;
using Correction = ReprocessSettings::Correction;

std::set<std::string> stringSet(const SettingsReader& r, const std::string& key) {
  const auto list = r.get<std::vector<std::string>>(key);
  return {list.begin(), list.end()};
}

// A map of names in which null entries (not set for this era) are left out.
std::map<std::string, std::string> nameMap(const SettingsReader& r, const std::string& key) {
  const Json& object = r.get<Json>(key);
  if (!object.is_object()) throw JecSysError(r.where() + ": '" + key + "' must be an object");
  std::map<std::string, std::string> names;
  for (auto it = object.begin(); it != object.end(); ++it) {
    if (it.value().is_null() || it.key().rfind('_', 0) == 0) continue;
    if (!it.value().is_string()) throw JecSysError(r.where() + "." + key + ": '" + it.key() + "' must be a string");
    names[it.key()] = it.value().get<std::string>();
  }
  return names;
}

// A string that must be set (not null) for the epoch.
std::string required(const SettingsReader& r, const std::string& key) {
  if (r.json().contains(key) && r.json().at(key).is_null()) {
    throw JecSysError(r.where() + ": '" + key + "' is not set for this epoch (null)");
  }
  return r.get<std::string>(key);
}

std::vector<Rule> parseRules(const SettingsReader& r, const std::string& key, bool withRange) {
  std::vector<Rule> rules;
  int index = 0;
  for (const Json& entry : r.get<std::vector<Json>>(key)) {
    const std::string where = r.where() + "." + key + "[" + std::to_string(index++) + "]";
    const SettingsReader e(entry, where,
                           withRange ? std::set<std::string>{"samples", "types", "range"}
                                     : std::set<std::string>{"samples", "types", "op"});
    Rule rule;
    rule.samples = stringSet(e, "samples");
    if (e.has("types")) rule.types = stringSet(e, "types");
    if (withRange) {
      const Json range = e.get<Json>("range");
      if (!range.is_array() || range.size() != 2 || !range[0].is_number() ||
          !(range[1].is_number() || range[1].is_null())) {
        throw JecSysError(where + ": range must be [min, max or null]");
      }
      rule.lo = range[0].get<double>();
      if (!range[1].is_null()) rule.hi = range[1].get<double>();
    } else {
      rule.op = e.get<std::string>("op");
      if (rule.op != "ratio" && rule.op != "diff") throw JecSysError(where + ": op must be ratio or diff");
    }
    rules.push_back(rule);
  }
  return rules;
}

Correction parseCorrection(const SettingsReader& corrections, const std::string& key) {
  const SettingsReader r =
      corrections.child(key, {"op", "apply", "sample", "tiers", "types", "notRatioTypes", "formula", "parameters",
                              "range", "ptFactor", "value"});
  Correction c;
  c.key = key;
  c.op = r.get<std::string>("op");
  if (c.op != "multiply" && c.op != "scale" && c.op != "divide" && c.op != "jerHybrid") {
    throw JecSysError(r.where() + ": op must be multiply, scale, divide or jerHybrid");
  }
  c.apply = r.get<bool>("apply");
  c.sample = r.get<std::string>("sample");
  c.tiers = stringSet(r, "tiers");
  if (r.has("types") && !r.json().at("types").is_null()) c.types = stringSet(r, "types");
  c.notRatioTypes = r.has("notRatioTypes") ? stringSet(r, "notRatioTypes") : std::set<std::string>{};
  if (c.op == "scale" || c.op == "divide") c.value = r.get<double>("value");
  if (c.op != "scale") {
    c.formula = r.get<std::string>("formula");
    std::tie(c.xmin, c.xmax) = r.range("range");
    if (c.op == "multiply") c.ptFactor = r.has("ptFactor") ? r.get<double>("ptFactor") : 1.0;
    if (c.apply) {
      if (!r.has("parameters") || r.json().at("parameters").is_null()) {
        throw JecSysError(r.where() + ": 'parameters' is not set for this epoch (null)");
      }
      c.parameters = r.get<std::vector<double>>("parameters");
    }
  }
  return c;
}

std::vector<ReprocessSettings::CombinedJec> parseCombined(const SettingsReader& jec, const std::string& key) {
  std::vector<ReprocessSettings::CombinedJec> combined;
  if (!jec.has(key) || jec.json().at(key).is_null()) return combined;
  for (const Json& entry : jec.get<std::vector<Json>>(key)) {
    const SettingsReader c(entry, jec.where() + "." + key, {"lumi", "corrector"});
    combined.push_back({c.get<std::vector<double>>("lumi"), c.get<std::vector<std::string>>("corrector")});
  }
  return combined;
}

}  // namespace

bool ReprocessSettings::Rule::matches(const std::string& sample, const std::string& type) const {
  return samples.count(sample) && (!types || types->count(type));
}

bool ReprocessSettings::Correction::matches(const std::string& tier, const std::string& type,
                                            const std::string& sample_) const {
  if (!(apply && sample_ == sample && tiers.count(tier))) return false;
  if (types && !types->count(type)) return false;
  return !(tier == "ratio" && notRatioTypes.count(type));
}

const std::string& ReprocessSettings::input(const std::string& key) const {
  const auto it = inputs.find(key);
  if (it == inputs.end()) throw JecSysError(where_ + ": inputs." + key + " is not set for this epoch");
  return it->second;
}

ReprocessSettings ReprocessSettings::parse(const nlohmann::json& json, const std::string& where,
                                           const Inputs& inputs) {
  const SettingsReader r(json, where,
                         {"verbose", "tiers", "etaBins", "types", "alphas", "fractions", "mpfComponents", "samples",
                          "products", "inputs", "names", "paths", "countsRebinX", "ratioFromDataMc", "zllMerge",
                          "writeOrig", "cleaning", "hadwRatioErrorScale", "ratioErrorsFromDataMc",
                          "multijetRatioWindow", "corrections", "snipe", "style", "jec"});
  ReprocessSettings s;
  s.where_ = where;
  s.verbose = r.get<bool>("verbose");
  s.tiers = r.get<std::vector<std::string>>("tiers");
  for (const auto& bin : r.get<std::vector<std::vector<double>>>("etaBins")) {
    if (bin.size() != 2) throw JecSysError(where + ": etaBins must be pairs [eta1, eta2]");
    s.etaBins.emplace_back(bin[0], bin[1]);
  }
  s.types = r.get<std::vector<std::string>>("types");
  s.alphas = r.get<std::vector<double>>("alphas");
  s.fractions = stringSet(r, "fractions");
  s.mpfComponents = stringSet(r, "mpfComponents");
  s.samples = r.get<std::vector<std::string>>("samples");

  const Json& products = r.get<Json>("products");
  for (auto it = products.begin(); it != products.end(); ++it) {
    if (it.key().rfind('_', 0) == 0 || it.value().is_null()) continue;
    const SettingsReader p(it.value(), where + ".products." + it.key(), {"tiers", "etaBins", "types", "alphas"});
    Product product;
    product.tiers = stringSet(p, "tiers");
    product.types = stringSet(p, "types");
    for (int bin : p.get<std::vector<int>>("etaBins")) product.etaBins.insert(bin);
    for (double alpha : p.get<std::vector<double>>("alphas")) product.alphas.insert(alpha);
    s.products[it.key()] = product;
  }
  for (const std::string& sample : s.samples) {
    if (!s.products.count(sample)) throw JecSysError(where + ": no 'products' entry for " + sample);
  }

  const SettingsReader in = r.child("inputs", {"multijet", "incjet", "pfjet_data", "pfjet_mc", "hadw", "gamjet",
                                               "zeejet", "zmmjet", "zllDirectory", "incjetEra"});
  for (const char* key : {"multijet", "incjet", "pfjet_data", "pfjet_mc", "hadw", "gamjet", "zeejet", "zmmjet"}) {
    if (in.has(key) && !in.json().at(key).is_null()) s.inputs[key] = inputs.resolvePath(in.get<std::string>(key));
  }
  if (in.has("zllDirectory") && !in.json().at("zllDirectory").is_null()) {
    s.zllDirectory = in.get<std::string>("zllDirectory");
  }
  if (in.has("incjetEra") && !in.json().at("incjetEra").is_null()) s.incjetEra = in.get<std::string>("incjetEra");

  const SettingsReader names = r.child("names", {"multijet", "hadw", "gamjet", "zll"});
  s.names = {nameMap(names, "multijet"), nameMap(names, "hadw"), nameMap(names, "gamjet"), nameMap(names, "zll")};
  s.paths = nameMap(r, "paths");
  s.countsRebinX = r.get<std::map<std::string, int>>("countsRebinX");
  s.ratioFromDataMc = parseRules(r, "ratioFromDataMc", false);

  const SettingsReader merge = r.child("zllMerge", {"weights", "ptMin"});
  s.zllMergeWeights = graphTools::parseMergeWeights(merge.get<std::string>("weights"));
  if (!merge.json().at("ptMin").is_null()) s.zllMergePtMin = merge.get<double>("ptMin");
  s.writeOrig = r.get<bool>("writeOrig");

  const SettingsReader cleaning = r.child("cleaning", {"maxError", "minEvents", "minEventsSamples", "ptRanges"});
  s.maxError = cleaning.get<double>("maxError");
  s.minEvents = cleaning.get<double>("minEvents");
  s.minEventsSamples = stringSet(cleaning, "minEventsSamples");
  s.ptRanges = parseRules(cleaning, "ptRanges", true);

  const Json& hadwScale = r.get<Json>("hadwRatioErrorScale");
  for (auto it = hadwScale.begin(); it != hadwScale.end(); ++it) {
    if (!it.value().is_null()) s.hadwRatioErrorScale[it.key()] = it.value().get<double>();
  }
  s.ratioErrorsFromDataMc = stringSet(r, "ratioErrorsFromDataMc");
  s.multijetRatioWindow = r.get<double>("multijetRatioWindow");

  const Json& corrections = r.get<Json>("corrections");
  std::set<std::string> keys = {"order"};
  for (auto it = corrections.begin(); it != corrections.end(); ++it) keys.insert(it.key());
  const SettingsReader c(corrections, where + ".corrections", keys);
  for (const std::string& key : c.get<std::vector<std::string>>("order")) {
    if (!corrections.contains(key)) throw JecSysError(c.where() + ": no correction '" + key + "' (order)");
    s.corrections.push_back(parseCorrection(c, key));
  }

  const Json& snipe = r.get<Json>("snipe");
  for (auto it = snipe.begin(); it != snipe.end(); ++it) {
    if (it.key().rfind('_', 0) == 0) continue;
    for (const auto& pair : it.value().get<std::vector<std::vector<double>>>()) {
      if (pair.size() != 2) throw JecSysError(where + ".snipe." + it.key() + ": entries are [centre, half width]");
      s.snipe[it.key()].emplace_back(pair[0], pair[1]);
    }
  }

  const SettingsReader style = r.child("style", {"marker", "color", "markerSize", "frame"});
  const Json& marker = style.get<Json>("marker");
  for (auto it = marker.begin(); it != marker.end(); ++it) {
    for (auto jt = it.value().begin(); jt != it.value().end(); ++jt) {
      s.marker[it.key()][jt.key()] =
          inputTools::rootConstant(jt.value().get<std::string>(), style.where() + ".marker." + it.key());
    }
  }
  for (const auto& [key, name] : style.get<std::map<std::string, std::string>>("color")) {
    s.color[key] = inputTools::rootConstant(name, style.where() + ".color");
  }
  s.markerSize = style.get<std::map<std::string, double>>("markerSize");
  const SettingsReader frame = style.child("frame", {"nbins", "range", "minimum", "maximum", "title"});
  s.frame.nbins = frame.get<int>("nbins");
  std::tie(s.frame.xmin, s.frame.xmax) = frame.range("range");
  s.frame.minimum = frame.get<double>("minimum");
  s.frame.maximum = frame.get<double>("maximum");
  s.frame.title = frame.get<std::string>("title");

  const SettingsReader jec =
      r.child("jec", {"directory", "algorithm", "etaWeights", "etaWeightsObject", "etaWeightsFirstBin", "jetArea",
                      "rho", "inversionRange", "inversion", "ptBins", "correctors", "combined", "combinedDp",
                      "uncertainty", "histograms"});
  s.jecDirectory = inputs.resolvePath(required(jec, "directory"));
  s.jecAlgorithm = jec.get<std::string>("algorithm");
  s.etaWeights = inputs.resolvePath(required(jec, "etaWeights"));
  s.etaWeightsObject = jec.get<std::string>("etaWeightsObject");
  s.etaWeightsFirstBin = jec.get<int>("etaWeightsFirstBin");
  if (s.etaWeightsFirstBin != 0 && s.etaWeightsFirstBin != 1) {
    throw JecSysError(jec.where() + ": etaWeightsFirstBin must be 0 or 1");
  }
  s.jetArea = jec.get<double>("jetArea");
  s.rhoAverage = jec.get<double>("rho");
  std::tie(s.inversionMin, s.inversionMax) = jec.range("inversionRange");
  s.inversion = jec.get<std::string>("inversion");
  if (s.inversion != "getx" && s.inversion != "memo" && s.inversion != "secant") {
    throw JecSysError(jec.where() + ": inversion must be getx, memo or secant");
  }
  s.ptBins = jec.get<std::vector<double>>("ptBins");

  const Json& correctors = jec.get<Json>("correctors");
  for (auto it = correctors.begin(); it != correctors.end(); ++it) {
    if (it.key().rfind('_', 0) == 0) continue;
    if (it.value().is_null()) {
      throw JecSysError(jec.where() + ".correctors: '" + it.key() + "' is not set for this epoch (null)");
    }
    s.correctors[it.key()] = it.value().get<std::vector<std::string>>();
  }
  for (const char* key : {"run1", "old", "l1flat", "l1pt", "l2c", "l2s"}) {
    if (!s.correctors.count(key)) throw JecSysError(jec.where() + ".correctors: '" + std::string(key) + "' is missing");
  }
  s.combined = parseCombined(jec, "combined");
  if (s.combined.empty()) throw JecSysError(jec.where() + ": 'combined' is not set for this epoch");
  s.combinedDp = parseCombined(jec, "combinedDp");
  const SettingsReader unc = jec.child("uncertainty", {"reference", "file", "sources"});
  const SettingsReader reference = unc.child("reference", {"file", "source"});
  s.uncertaintyReference = {reference.get<std::string>("file"), reference.get<std::string>("source")};
  s.uncertaintyFile = required(unc, "file");
  s.uncertaintySources = unc.get<std::map<std::string, std::string>>("sources");
  for (const char* key : {"total", "ref", "pt", "hcal", "ecal", "pu", "noflv"}) {
    if (!s.uncertaintySources.count(key)) {
      throw JecSysError(unc.where() + ".sources: '" + std::string(key) + "' is missing");
    }
  }
  for (const Json& entry : jec.get<std::vector<Json>>("histograms")) {
    if (!entry.is_array() || entry.size() != 4) {
      throw JecSysError(jec.where() + ".histograms: entries are [key, name, title, fill or null]");
    }
    BandHistogram h{entry[0].get<std::string>(), entry[1].get<std::string>(), entry[2].get<std::string>(), {}};
    if (!entry[3].is_null()) {
      inputTools::rootConstant(entry[3].at(0).get<std::string>(), jec.where() + ".histograms");
      h.fill = std::make_pair(entry[3].at(0).get<std::string>(), entry[3].at(1).get<double>());
    }
    s.histograms.push_back(h);
  }
  return s;
}
